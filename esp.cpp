#include "offsets.h"
#include <math.h>
#include <windows.h>
#include <stdio.h>
#include <gl/gl.h>

// Vector3 and Vector2 structs
struct Vector3 { float x, y, z; };
struct Vector2 { float x, y; };

// Debug log file
void DebugLog(const char* fmt, ...) {
    FILE* f = fopen("c:\\Users\\YFSUSER\\OneDrive\\Desktop\\esp\\esp_debug.log", "a");
    if (!f) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fprintf(f, "\n");
    fclose(f);
}

// ---- OpenGL wglSwapBuffers inline hook (safe x86 trampoline) ----
typedef BOOL (__stdcall* twglSwapBuffers)(HDC hdc);
twglSwapBuffers owglSwapBuffers = nullptr;
BYTE originalBytes[5] = { 0 };
void* hookAddress = nullptr;

// Çizim fonksiyonumuz
void DrawGLBox() {
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glColor3f(1.0f, 0.0f, 0.0f); // Kırmızı
    glLineWidth(2.0f);
    glBegin(GL_LINE_LOOP);
        glVertex2f(-0.1f, -0.1f);
        glVertex2f( 0.1f, -0.1f);
        glVertex2f( 0.1f,  0.1f);
        glVertex2f(-0.1f,  0.1f);
    glEnd();

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
}

// WorldToScreen transformation
bool WorldToScreen(Vector3 pos, Vector2& screen, float* matrix, int width, int height) {
    float w = pos.x * matrix[3] + pos.y * matrix[7] + pos.z * matrix[11] + matrix[15];
    if (w < 0.01f) return false;
    float x = pos.x * matrix[0] + pos.y * matrix[4] + pos.z * matrix[8] + matrix[12];
    float y = pos.x * matrix[1] + pos.y * matrix[5] + pos.z * matrix[9] + matrix[13];
    screen.x = (width / 2) + (width / 2) * (x / w);
    screen.y = (height / 2) - (height / 2) * (y / w);
    return true;
}

// Bizim kanca fonksiyonumuz
BOOL __stdcall hkwglSwapBuffers(HDC hdc) {
    // Önce ekrana çizimi yapıyoruz
    DrawGLBox();

    // Orijinal fonksiyonu çağırabilmek için hook'u geçici olarak kaldırıyoruz
    DWORD oldProtect;
    VirtualProtect(hookAddress, 5, PAGE_EXECUTE_READWRITE, &oldProtect);
    memcpy(hookAddress, originalBytes, 5);

    // Orijinal fonksiyonu yürüt
    BOOL result = owglSwapBuffers(hdc);

    // Hook'u tekrar yerleştiriyoruz
    BYTE jump[5] = { 0xE9, 0, 0, 0, 0 };
    DWORD relativeAddress = ((DWORD)hkwglSwapBuffers - (DWORD)hookAddress) - 5;
    memcpy(&jump[1], &relativeAddress, 4);
    memcpy(hookAddress, jump, 5);
    VirtualProtect(hookAddress, 5, oldProtect, &oldProtect);

    return result;
}

DWORD WINAPI HookThread(HMODULE hModule) {
    // opengl32.dll yüklenene kadar güvenli bekleme
    HMODULE hTargetDll = NULL;
    while (!hTargetDll) {
        hTargetDll = GetModuleHandleA("opengl32.dll");
        Sleep(100);
    }

    // Resolve offsets while we wait
    Offsets::InitializeOffsets();
    DebugLog("[ESP] InitializeOffsets done. EntityList=0x%X ViewMatrix=0x%X",
        Offsets::ENTITY_LIST_OFFSET, Offsets::VIEW_MATRIX_OFFSET);

    hookAddress = (void*)GetProcAddress(hTargetDll, "wglSwapBuffers");
    owglSwapBuffers = (twglSwapBuffers)hookAddress;

    if (hookAddress) {
        DWORD oldProtect;
        VirtualProtect(hookAddress, 5, PAGE_EXECUTE_READWRITE, &oldProtect);

        // Orijinal 5 byte'ı yedekle
        memcpy(originalBytes, hookAddress, 5);

        // JMP (0xE9) komutunu hazırla
        BYTE jump[5] = { 0xE9, 0, 0, 0, 0 };
        DWORD relativeAddress = ((DWORD)hkwglSwapBuffers - (DWORD)hookAddress) - 5;
        memcpy(&jump[1], &relativeAddress, 4);

        // Yamalamayı yap
        memcpy(hookAddress, jump, 5);
        VirtualProtect(hookAddress, 5, oldProtect, &oldProtect);
        DebugLog("[ESP] wglSwapBuffers hooked at 0x%X", hookAddress);
    } else {
        DebugLog("[ESP] wglSwapBuffers not found");
    }

    // END tuşuna basılana kadar bekle, basılırsa temizle ve çık
    while (!GetAsyncKeyState(VK_END)) {
        Sleep(100);
    }

    // Çıkışta orijinal byte'ları geri yükle
    if (hookAddress) {
        DWORD oldProtect;
        VirtualProtect(hookAddress, 5, PAGE_EXECUTE_READWRITE, &oldProtect);
        memcpy(hookAddress, originalBytes, 5);
        VirtualProtect(hookAddress, 5, oldProtect, &oldProtect);
        DebugLog("[ESP] Hook removed, exiting cleanly.");
    }

    FreeLibraryAndExitThread(hModule, 0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        CloseHandle(CreateThread(nullptr, 0, (LPTHREAD_START_ROUTINE)HookThread, hModule, 0, nullptr));
    }
    return TRUE;
}