#include <windows.h>
#include <tlhelp32.h>
#include <iostream>
#include <string>
#include <cstring>

// Check if the current process has administrator privileges
bool IsElevated() {
    BOOL isElevated = FALSE;
    HANDLE hToken = NULL;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        TOKEN_ELEVATION te;
        DWORD dwSize = sizeof(te);
        if (GetTokenInformation(hToken, TokenElevation, &te, sizeof(te), &dwSize)) {
            isElevated = te.TokenIsElevated;
        }
        CloseHandle(hToken);
    }
    return isElevated != FALSE;
}

// Relaunch self with UAC elevation (run as administrator)
bool RelaunchElevated() {
    char exePath[MAX_PATH];
    GetModuleFileNameA(NULL, exePath, MAX_PATH);

    SHELLEXECUTEINFOA sei = { sizeof(sei) };
    sei.lpVerb = "runas";
    sei.lpFile = exePath;
    sei.lpParameters = "";
    sei.nShow = SW_SHOWNORMAL;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;

    if (ShellExecuteExA(&sei)) {
        if (sei.hProcess) CloseHandle(sei.hProcess);
        return true;
    }
    return false;
}

// Case-insensitive process name match for hl.exe and cstrike.exe
DWORD GetProcessIdByName(const char* targetName) {
    DWORD pid = 0;
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) {
        std::cout << "[INJECTOR] Failed to create process snapshot. Error: " << GetLastError() << std::endl;
        return 0;
    }

    PROCESSENTRY32 pe32;
    pe32.dwSize = sizeof(PROCESSENTRY32);

    if (Process32First(hSnapshot, &pe32)) {
        do {
            if (_stricmp(pe32.szExeFile, targetName) == 0) {
                pid = pe32.th32ProcessID;
                break;
            }
        } while (Process32Next(hSnapshot, &pe32));
    }
    CloseHandle(hSnapshot);
    return pid;
}

int main() {
    // Auto-elevate so we can open the game with PROCESS_ALL_ACCESS
    if (!IsElevated()) {
        std::cout << "[INJECTOR] Requesting administrator privileges..." << std::endl;
        if (RelaunchElevated()) {
            return 0; // elevated copy is now running
        }
        std::cout << "[INJECTOR] Failed to elevate. Run as administrator manually." << std::endl;
        system("pause");
        return 1;
    }

    // Build absolute path to hile.dll next to this exe (game's cwd is its own folder)
    char exeDir[MAX_PATH];
    GetModuleFileNameA(NULL, exeDir, MAX_PATH);
    char* lastSlash = strrchr(exeDir, '\\');
    if (lastSlash) *(lastSlash + 1) = '\0';
    std::string dllPath = std::string(exeDir) + "hile.dll";

    const char* processNames[] = { "hl.exe", "cstrike.exe" };
    DWORD targetPID = 0;
    const char* matchedName = nullptr;

    std::cout << "[INJECTOR] Waiting for CS 1.6 process (hl.exe / cstrike.exe)..." << std::endl;

    // Wait loop: keep scanning until the game process appears
    while (true) {
        for (int i = 0; i < 2; i++) {
            targetPID = GetProcessIdByName(processNames[i]);
            if (targetPID != 0) {
                matchedName = processNames[i];
                break;
            }
        }
        if (targetPID != 0) break;
        Sleep(1000);
    }

    std::cout << "[INJECTOR] Resolved target: " << matchedName << " (PID: " << targetPID << ")" << std::endl;

    HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, targetPID);
    if (!hProcess) {
        std::cout << "[INJECTOR] OpenProcess failed. Error: " << GetLastError() << std::endl;
        system("pause");
        return 1;
    }

    SIZE_T pathSize = (dllPath.size() + 1) * sizeof(char);

    LPVOID remoteBuffer = VirtualAllocEx(hProcess, NULL, pathSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remoteBuffer) {
        std::cout << "[INJECTOR] VirtualAllocEx failed. Error: " << GetLastError() << std::endl;
        CloseHandle(hProcess);
        system("pause");
        return 1;
    }

    if (!WriteProcessMemory(hProcess, remoteBuffer, dllPath.c_str(), pathSize, NULL)) {
        std::cout << "[INJECTOR] WriteProcessMemory failed. Error: " << GetLastError() << std::endl;
        VirtualFreeEx(hProcess, remoteBuffer, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        system("pause");
        return 1;
    }

    HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, (LPTHREAD_START_ROUTINE)LoadLibraryA, remoteBuffer, 0, NULL);
    if (!hThread) {
        std::cout << "[INJECTOR] CreateRemoteThread failed. Error: " << GetLastError() << std::endl;
        VirtualFreeEx(hProcess, remoteBuffer, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        system("pause");
        return 1;
    }

    WaitForSingleObject(hThread, INFINITE);
    DWORD exitCode = 0;
    GetExitCodeThread(hThread, &exitCode);
    if (exitCode == 0) {
        std::cout << "[INJECTOR] LoadLibraryA failed (DLL not loaded). Check that hile.dll exists at:" << std::endl;
        std::cout << "[INJECTOR] " << dllPath << std::endl;
    } else {
        std::cout << "[INJECTOR] hile.dll injected successfully into " << matchedName << " (PID: " << targetPID << ")" << std::endl;
    }
    std::cout << "[INJECTOR] Done. Press any key to exit." << std::endl;

    VirtualFreeEx(hProcess, remoteBuffer, 0, MEM_RELEASE);
    CloseHandle(hThread);
    CloseHandle(hProcess);
    system("pause");
    return 0;
}