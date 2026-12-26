#include <windows.h>
#include <tlhelp32.h>
#include <iostream>
#include <string>
#include <cstdint>
#include <thread>
#include <atomic>

DWORD FindProcessId(const std::wstring& name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do { if (name == pe.szExeFile) { pid = pe.th32ProcessID; break; } }
        while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

uintptr_t GetModuleBase(DWORD pid, const std::wstring& moduleName) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{}; me.dwSize = sizeof(me);
    uintptr_t base = 0;
    if (Module32FirstW(snap, &me)) {
        do { if (moduleName == me.szModule) { base = (uintptr_t)me.modBaseAddr; break; } }
        while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return base;
}

bool Read32(HANDLE hproc, uintptr_t address, uint32_t& out) {
    SIZE_T br = 0;
    return ReadProcessMemory(hproc, (LPCVOID)address, &out, 4, &br) && br == 4;
}

bool ReadFloat(HANDLE hproc, uintptr_t address, float& out) {
    SIZE_T br = 0;
    return ReadProcessMemory(hproc, (LPCVOID)address, &out, sizeof(float), &br) && br == sizeof(float);
}

bool WriteFloat(HANDLE hproc, uintptr_t address, float value) {
    SIZE_T bw = 0;
    return WriteProcessMemory(hproc, (LPVOID)address, &value, sizeof(float), &bw) && bw == sizeof(float);
}

std::atomic<bool> g_running = true;

void NoRecoilThread(HANDLE hproc, uintptr_t base) {
    while (g_running) {
        uint32_t localPlayerPtr = 0;
        if (Read32(hproc, base + 0x17E0A8, localPlayerPtr) && localPlayerPtr != 0) {
            WriteFloat(hproc, (uintptr_t)localPlayerPtr + 0x40, 0.0f);
        }
        Sleep(1);
    }
}

int main() {
    DWORD pid = FindProcessId(L"ac_client.exe");
    if (!pid) { std::cout << "AC not running\n"; return 1; }

    HANDLE hproc = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, pid);
    if (!hproc) { std::cout << "OpenProcess err " << GetLastError() << "\n"; return 1; }

    uintptr_t base = GetModuleBase(pid, L"ac_client.exe");
    std::cout << "base = 0x" << std::hex << base << std::dec << "\n";

    std::thread recoilThread(NoRecoilThread, hproc, base);
    recoilThread.detach();

    uint32_t playerPtr = 0;
    if (!Read32(hproc, base + 0x17E0A8, playerPtr)) { CloseHandle(hproc); return 1; }
    std::cout << "LocalPlayer = 0x" << std::hex << playerPtr << std::dec << "\n";

    if (playerPtr == 0) {
        std::cout << "LocalPlayer is null (maybe not in game yet)\n";
        CloseHandle(hproc);
        return 1;
    }

    uint32_t ammoRifle = 0;
    if (!Read32(hproc, (uintptr_t)playerPtr + 0x140, ammoRifle)) { CloseHandle(hproc); return 1; }
    std::cout << "Assault Rifle Ammo = " << ammoRifle << "\n";

    uint32_t ammoPistol = 0;
    if (!Read32(hproc, (uintptr_t)playerPtr + 0x12C, ammoPistol)) { CloseHandle(hproc); return 1; }
    std::cout << "Assault Pistol Ammo = " << ammoPistol << "\n";

    uint32_t health = 0, armor = 0;
    Read32(hproc, (uintptr_t)playerPtr + 0xEC, health);
    Read32(hproc, (uintptr_t)playerPtr + 0xF0, armor);
    std::cout << "Health = " << health << ", Armor = " << armor << "\n";

    uint32_t posX = 0, posY = 0, posZ = 0;
    Read32(hproc, (uintptr_t)playerPtr + 0x2C, posX);
    Read32(hproc, (uintptr_t)playerPtr + 0x30, posY);
    Read32(hproc, (uintptr_t)playerPtr + 0x28, posZ);
    std::cout << "Position: X=" << posX << " Y=" << posY << " Z=" << posZ << "\n";
    
    int newValue = 9999;
    int newPistol = 9999;
    int newHp = 500;
    int newArmor = 500;

    while (true) {
        BOOL wpm = WriteProcessMemory(hproc, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(playerPtr) + 0x140), &newValue, sizeof(newValue), NULL);
        BOOL wpmm = WriteProcessMemory(hproc, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(playerPtr) + 0xEC), &newHp, sizeof(newHp), NULL);
        BOOL wpa = WriteProcessMemory(hproc, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(playerPtr) + 0xF0), &newArmor, sizeof(newArmor), NULL);
        BOOL wpaa = WriteProcessMemory(hproc, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(playerPtr) + 0x12C), &newPistol, sizeof(newPistol), NULL);
        Sleep(50);
    }

    g_running = false;
    Sleep(100);
    CloseHandle(hproc);
    return 0;
}