// pg2read.exe - external memory probe for Pixel Gun 2 (READ-ONLY, no injection)
// MSVC x64: cl /nologo /O2 /MT /EHsc /W3 pg2read.cpp /Fe:pg2read.exe /link psapi.lib
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>

static DWORD FindProc(const char* name){
    DWORD pid = 0;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32 pe; pe.dwSize = sizeof(pe);
    if (Process32First(s, &pe)) do {
        if (!_stricmp(pe.szExeFile, name)) { pid = pe.th32ProcessID; break; }
    } while (Process32Next(s, &pe));
    CloseHandle(s);
    return pid;
}

int main(){
    printf("==== PG2 memory probe (read-only) ====\n");
    DWORD pid = FindProc("Pixel Gun 2.exe");
    if (!pid){ printf("[!] Pixel Gun 2.exe no esta corriendo\n"); getchar(); return 1; }
    printf("[*] pid=%u\n", pid);

    HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!hp){ printf("[!] OpenProcess(read) fallo %u (corre como admin)\n", GetLastError()); getchar(); return 1; }
    printf("[*] OpenProcess(read) OK\n");

    // module list for base addresses
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    MODULEENTRY32 me; me.dwSize = sizeof(me);
    DWORD_PTR gameBase=0, ga=0, up=0;
    if (snap != INVALID_HANDLE_VALUE && Module32First(snap, &me)) do {
        if (!_stricmp(me.szModule, "Pixel Gun 2.exe")) gameBase = (DWORD_PTR)me.modBaseAddr;
        if (!_stricmp(me.szModule, "GameAssembly.dll")) ga = (DWORD_PTR)me.modBaseAddr;
        if (!_stricmp(me.szModule, "UnityPlayer.dll")) up = (DWORD_PTR)me.modBaseAddr;
    } while (Module32Next(snap, &me));
    CloseHandle(snap);

    printf("[*] gameBase   = 0x%llX\n", (unsigned long long)gameBase);
    printf("[*] GameAssembly=0x%llX\n", (unsigned long long)ga);
    printf("[*] UnityPlayer =0x%llX\n", (unsigned long long)up);
    if (!ga){ printf("[!] no encontre GameAssembly.dll\n"); getchar(); return 1; }

    // read first bytes of GameAssembly -> expect "MZ"
    BYTE mz[2] = {0,0};
    SIZE_T r = 0;
    if (ReadProcessMemory(hp, (LPCVOID)ga, mz, 2, &r) && r == 2){
        printf("[*] GameAssembly[0..2] = %02X %02X (MZ=%c%c)\n", mz[0], mz[1], mz[0], mz[1]);
        if (mz[0]==0x4D && mz[1]==0x5A) printf("[+] ReadProcessMemory FUNCIONA - podemos leer el proceso\n");
        else printf("[!] leyo algo raro, no es MZ\n");
    } else {
        printf("[!] ReadProcessMemory fallo en base %u\n", GetLastError());
    }

    // validate PE header / get ImageBase + SizeOfImage via local read of headers
    {
        DWORD e_lfanew=0; r=0;
        if (ReadProcessMemory(hp, (LPCVOID)(ga+0x3C), &e_lfanew, 4, &r) && r==4){
            DWORD sig=0;
            if (ReadProcessMemory(hp, (LPCVOID)(ga+e_lfanew), &sig, 4, &r) && r==4){
                printf("[*] PE magic @+0x%X = %08X (%s)\n", e_lfanew, sig, sig==0x4550?"PE32/64":"?");
            }
        }
    }

    // count how many distinct writable/committed regions we can read (a sign the game is readable broadly)
    SIZE_T readRegions = 0; SIZE_T totalBytes = 0;
    MEMORY_BASIC_INFORMATION mbi;
    DWORD_PTR addr = 0;
    while (addr < (1ULL<<47)){
        if (!VirtualQueryEx(hp, (LPCVOID)addr, &mbi, sizeof(mbi))) break;
        DWORD_PTR sz = mbi.RegionSize;
        bool usable = mbi.State == MEM_COMMIT && !(mbi.Protect & PAGE_GUARD) &&
                      (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE ||
                       mbi.Protect == PAGE_EXECUTE_READ);
        if (usable){
            BYTE probe[4]; SIZE_T got = 0;
            if (ReadProcessMemory(hp, (LPCVOID)addr, probe, 4, &got) && got == 4){
                readRegions++; totalBytes += sz;
            }
        }
        addr = (DWORD_PTR)mbi.BaseAddress + sz;
    }
    printf("[*] regiones legibles (writable/exec-readable): %Iu (%llu bytes total)\n", readRegions, (unsigned long long)totalBytes);

    // optional: a GameAssembly data scan for a known GUID/reference? skip for now.
    CloseHandle(hp);
    printf("\n[*] probe listo. si dice [+] ReadProcessMemory FUNCIONA, seguimos con el ESP external.\n");
    getchar();
    return 0;
}
