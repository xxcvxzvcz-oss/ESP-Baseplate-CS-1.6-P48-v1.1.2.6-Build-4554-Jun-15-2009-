#ifndef OFFSETS_H
#define OFFSETS_H

#include <windows.h>
#include <psapi.h>

namespace Offsets {
    // Verified static base game structures from live memory scanning
    inline uintptr_t LOCAL_PLAYER_OFFSET     = 0x11D640;   // client.dll base
    inline uintptr_t PLAYER_TEAM_OFFSET      = 0x1BF628;   // LocalPlayer + Offset
    inline uintptr_t PLAYER_HEALTH_OFFSET    = 0x160;      // EntityPlayer + Offset

    // Dynamic runtime hooks initialized via dynamic AOB scanning
    inline uintptr_t HUD_REDRAW_OFFSET       = 0;   // relative offset in client.dll
    inline uintptr_t ENTITY_LIST_OFFSET      = 0;   // absolute pointer to entity list
    inline uintptr_t VIEW_MATRIX_OFFSET      = 0;   // relative offset in hw.dll

    // High-performance Signature Scanner (Array of Bytes)
    // Returns RELATIVE offset from module base (not absolute address)
    inline uintptr_t FindPattern(const char* moduleName, const char* pattern, const char* mask) {
        uintptr_t moduleBase = (uintptr_t)GetModuleHandleA(moduleName);
        if (!moduleBase) return 0;

        MODULEINFO modInfo;
        GetModuleInformation(GetCurrentProcess(), (HMODULE)moduleBase, &modInfo, sizeof(MODULEINFO));
        uintptr_t size = modInfo.SizeOfImage;

        for (uintptr_t i = 0; i < size - strlen(mask); i++) {
            bool found = true;
            for (uintptr_t j = 0; j < strlen(mask); j++) {
                if (mask[j] != '?' && *(char*)(moduleBase + i + j) != pattern[j]) {
                    found = false;
                    break;
                }
            }
            if (found) return i; // relative offset
        }
        return 0;
    }

    // Resolves engine modifications and builds the core hooks automatically
    inline bool InitializeOffsets() {
        uintptr_t clientBase = (uintptr_t)GetModuleHandleA("client.dll");
        uintptr_t hwBase = (uintptr_t)GetModuleHandleA("hw.dll");

        HUD_REDRAW_OFFSET  = FindPattern("client.dll", "\x55\x8B\xEC\x83\xEC\x00\x53\x56\x57\x8B\xF1", "xxxxx?xxxxx");
        VIEW_MATRIX_OFFSET = FindPattern("hw.dll", "\x00\x00\x80\x3F\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x80\xBF", "xxxxxxxxxxxxxxxx");

        // Entity list signature: the 4 bytes after the opcode are the absolute address of the list pointer
        uintptr_t entSig = FindPattern("client.dll", "\x8B\x04\x85\x00\x00\x00\x00\x85\xC0\x74\x00\x8B\x4C", "xxx????xxx?xx");
        if (entSig && clientBase) {
            ENTITY_LIST_OFFSET = *(uintptr_t*)(clientBase + entSig + 3);
        }
        return (HUD_REDRAW_OFFSET != 0 && VIEW_MATRIX_OFFSET != 0 && ENTITY_LIST_OFFSET != 0);
    }
}
#endif