// PG2Mod.exe - launcher + user-mode manual mapper for Pixel Gun 2
// MSVC x64: cl /nologo /O2 /MT /EHsc /W3 PG2Mod.cpp /Fe:PG2Mod.exe /link user32.lib advapi32.lib
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static const char* HACKDLL = "pg2sdk.dll";   // default internal dll (overridable via argv[2])

static FILE* glog = 0;
#define LLOG(...) do{ if(glog){fprintf(glog,__VA_ARGS__); fflush(glog);} }while(0)

// enable SeDebugPrivilege so PROCESS_ALL_ACCESS actually grants VM_OPERATION/
// VM_WRITE on another user/elevated process (required for VirtualAllocEx/WriteRemote).
static bool EnableDebugPrivilege(){
    HANDLE htok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &htok)) return false;
    TOKEN_PRIVILEGES tp;
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (!LookupPrivilegeValueA(NULL, "SeDebugPrivilege", &tp.Privileges[0].Luid)){ CloseHandle(htok); return false; }
    AdjustTokenPrivileges(htok, FALSE, &tp, 0, NULL, NULL);
    bool ok = (GetLastError() == ERROR_SUCCESS);
    CloseHandle(htok);
    return ok;
}

// ---- find process by exe name ----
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

// ---- launch the game exe ----
static bool LaunchGame(const char* exePath){
    printf("[*] launching %s\n", exePath);
    STARTUPINFOA si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    char cmd[MAX_PATH * 2];
    snprintf(cmd, sizeof(cmd), "\"%s\"", exePath);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)){
        printf("[!] CreateProcess failed: %u\n", GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// ---- get install dir by probing common steam paths ----
static bool FindGameExe(char* out, size_t n){
    const char* rel = "\\steamapps\\common\\Pixel Gun 2\\Pixel Gun 2.exe";
    const char* roots[] = {
        "C:\\Program Files (x86)\\Steam",
        "C:\\Program Files\\Steam",
        "D:\\Steam",
        "D:\\SteamLibrary",
        "E:\\Steam",
        "E:\\SteamLibrary"
    };
    for (auto r : roots){
        snprintf(out, n, "%s%s", r, rel);
        if (GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return true;
    }
    // registry steam path fallback
    HKEY k;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", 0, KEY_READ, &k) == ERROR_SUCCESS){
        char sp[MAX_PATH]; DWORD sz = sizeof(sp);
        if (RegQueryValueExA(k, "SteamPath", NULL, NULL, (LPBYTE)sp, &sz) == ERROR_SUCCESS){
            snprintf(out, n, "%.*s%s", MAX_PATH, sp, rel);
            if (GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES){ RegCloseKey(k); return true; }
        }
        RegCloseKey(k);
    }
    return false;
}

// ================= user-mode manual mapper =================
typedef struct _MAPPED {
    HMODULE mod;           // local module pointer (for reading)
    DWORD_PTR imageBase;
    DWORD entryRVA;
} MAPPED;

static bool WriteRemote(HANDLE hp, LPVOID dst, LPCVOID src, SIZE_T n){
    SIZE_T w = 0;
    return WriteProcessMemory(hp, dst, src, n, &w) && w == n;
}
typedef void* (*LoadLibraryA_t)(const char*);
typedef void* (*GetProcAddress_t)(void*, const char*);

static DWORD_PTR ReadRemotePe(HANDLE hp, DWORD_PTR a){
    DWORD_PTR v = 0; SIZE_T r = 0;
    ReadProcessMemory(hp, (LPCVOID)a, &v, sizeof(v), &r);
    return (r == sizeof(v)) ? v : 0;
}

static FARPROC GetProcAddrRemote(HMODULE hMod, LPCSTR name){
    auto* dos = (IMAGE_DOS_HEADER*)hMod;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto* nt = (IMAGE_NT_HEADERS*)((BYTE*)hMod + dos->e_lfanew);
    auto* iod = &nt->OptionalHeader;
    auto* exp = (IMAGE_EXPORT_DIRECTORY*)((BYTE*)hMod + iod->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);
    if (!exp || !exp->NumberOfNames) return nullptr;
    DWORD* names = (DWORD*)((BYTE*)hMod + exp->AddressOfNames);
    WORD* ords  = (WORD*)((BYTE*)hMod + exp->AddressOfNameOrdinals);
    DWORD* funcs = (DWORD*)((BYTE*)hMod + exp->AddressOfFunctions);
    for (DWORD i = 0; i < exp->NumberOfNames; i++){
        const char* nm = (const char*)hMod + names[i];
        if (!strcmp(nm, name)){
            return (FARPROC)((BYTE*)hMod + funcs[ords[i]]);
        }
    }
    return nullptr;
}

// load a PE via the LoadLibraryA exported by our own module trick is not used;
// we resolve kernel32 by its base and call LoadLibraryA for imports.
static HMODULE GetKernel32(){
    static HMODULE h;
    if (h) return h;
    h = GetModuleHandleA("kernel32.dll");
    return h;
}

// minimal mapper: relies on resolving kernel32.GetProcAddress/LoadLibraryA in target
static bool ManualMap(HANDLE hp, const char* dllPath, DWORD* outEntryRva){
    HANDLE hf = CreateFileA(dllPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (hf == INVALID_HANDLE_VALUE){ printf("[!] can't open dll: %s (%u)\n", dllPath, GetLastError()); return false; }
    DWORD fsz = GetFileSize(hf, NULL);
    std::vector<BYTE> raw(fsz);
    {
        DWORD rd = 0; ReadFile(hf, raw.data(), fsz, &rd, NULL);
    }
    CloseHandle(hf);

    auto* dos = (IMAGE_DOS_HEADER*)raw.data();
    if (dos->e_magic != IMAGE_DOS_SIGNATURE){ printf("[!] bad dos sig\n"); return false; }
    auto* nt = (IMAGE_NT_HEADERS*)(raw.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE){ printf("[!] bad nt sig\n"); return false; }

    IMAGE_OPTIONAL_HEADER* opt = &nt->OptionalHeader;
    DWORD imageSize = opt->SizeOfImage;
    DWORD_PTR imageBase = opt->ImageBase;

    // 1. allocate remote image
    LPVOID remote = VirtualAllocEx(hp, NULL, imageSize, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!remote){ printf("[!] VirtualAllocEx remote failed %u\n", GetLastError()); return false; }

    // 2. write headers
    if (!WriteRemote(hp, remote, raw.data(), opt->SizeOfHeaders)){ printf("[!] write headers fail\n"); return false; }

    // 3. write sections
    IMAGE_SECTION_HEADER* secs = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++){
        auto* s = &secs[i];
        if (s->SizeOfRawData == 0) continue;
        if (!WriteRemote(hp, (BYTE*)remote + s->VirtualAddress, raw.data() + s->PointerToRawData, s->SizeOfRawData)){
            printf("[!] write section %d fail %u\n", i, GetLastError());
            VirtualFreeEx(hp, remote, 0, MEM_RELEASE);
            return false;
        }
    }

    // 4. fix relocations
    DWORD_PTR delta = (DWORD_PTR)remote - imageBase;
    DWORD relocRva = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].VirtualAddress;
    if (delta && relocRva){
        auto* reloc = (BYTE*)remote + relocRva;
        DWORD relocSize = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].Size;
        DWORD parsed = 0;
        while (parsed < relocSize){
            auto* blk = (IMAGE_BASE_RELOCATION*)(reloc + parsed);
            if (!blk->SizeOfBlock) break;
            DWORD cnt = (blk->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
            WORD* ents = (WORD*)(blk + 1);
            for (DWORD j = 0; j < cnt; j++){
                if ((ents[j] >> 12) == IMAGE_REL_BASED_DIR64 ||
                    (ents[j] >> 12) == IMAGE_REL_BASED_HIGHLOW){
                    DWORD_PTR* patch = (DWORD_PTR*)((BYTE*)remote + blk->VirtualAddress + (ents[j] & 0xFFF));
                    DWORD_PTR val = ReadRemotePe(hp, (DWORD_PTR)patch);
                    val += delta;
                    SIZE_T w = 0;
                    WriteProcessMemory(hp, patch, &val, sizeof(val), &w);
                }
            }
            parsed += blk->SizeOfBlock;
        }
    }

    // 5. resolve imports (user-mode: remote LoadLibraryA/GetProcAddress from kernel32)
    DWORD impRva = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (impRva){
        HMODULE k32 = GetKernel32();
        LoadLibraryA_t pLoadLib = (LoadLibraryA_t)GetProcAddrRemote(GetKernel32(), "LoadLibraryA");
        GetProcAddress_t pGetProc = (GetProcAddress_t)GetProcAddrRemote(GetKernel32(), "GetProcAddress");
        // write absolute pointers of the two functions into the image data (they are in kernel32, same address in target)
        auto* imp = (IMAGE_IMPORT_DESCRIPTOR*)((BYTE*)remote + impRva);
        while (imp->Name){
            const char* dllName = (const char*)((BYTE*)remote + imp->Name);
            HMODULE hDst = (HMODULE)pLoadLib(dllName);      // load in OUR process to get thunks
            // import thunk table in remote
            IMAGE_THUNK_DATA* thunk = (IMAGE_THUNK_DATA*)((BYTE*)remote + imp->FirstThunk);
            if (imp->OriginalFirstThunk){
                auto* oth = (IMAGE_THUNK_DATA*)((BYTE*)remote + imp->OriginalFirstThunk);
                while (oth->u1.AddressOfData){
                    BOOL bOrd = (BOOL)(oth->u1.Ordinal & IMAGE_ORDINAL_FLAG64);
                    DWORD_PTR fn;
                    if (bOrd){
                        fn = (DWORD_PTR)pGetProc(hDst, (LPCSTR)(oth->u1.Ordinal & 0xFFFF));
                    } else {
                        auto* byName = (IMAGE_IMPORT_BY_NAME*)((BYTE*)remote + oth->u1.AddressOfData);
                        fn = (DWORD_PTR)pGetProc(hDst, (LPCSTR)&byName->Name);
                    }
                    DWORD_PTR tmp = fn;
                    SIZE_T w = 0;
                    WriteProcessMemory(hp, (LPVOID)&thunk->u1.Function, &tmp, sizeof(tmp), &w);
                    oth++; thunk++;
                }
            }
            imp++;
        }
    }

    // 6. call DllMain(remote, DLL_PROCESS_ATTACH, NULL) via a thread in the target
    DWORD_PTR entry = (DWORD_PTR)remote + opt->AddressOfEntryPoint;
    HANDLE hThread = CreateRemoteThread(hp, NULL, 0,
        (LPTHREAD_START_ROUTINE)entry,
        NULL, 0, NULL);
    if (!hThread){ printf("[!] CreateRemoteThread fail %u\n", GetLastError()); return false; }
    WaitForSingleObject(hThread, 8000);
    CloseHandle(hThread);

    *outEntryRva = opt->AddressOfEntryPoint;
    printf("[*] mapped at 0x%llX, entry 0x%X\n", (unsigned long long)(uintptr_t)remote, opt->AddressOfEntryPoint);
    return true;
}

int main(int argc, char** argv){
    SetConsoleTitleA("PG2Mod loader");
    CreateDirectoryA("C:\\pg2", nullptr);
    glog = fopen("C:\\pg2\\loader.log", "w");
    LLOG("PG2Mod start\n");
    printf("==== PG2Mod - Pixel Gun 2 launcher ====\n");

    char exe[MAX_PATH];
    if (argc >= 2){
        snprintf(exe, sizeof(exe), "%s", argv[1]);
    } else if (!FindGameExe(exe, sizeof(exe))){
        printf("[!] no encuentro Pixel Gun 2.exe. pasalo por args: PG2Mod.exe \"C:\\...\\Pixel Gun 2.exe\"\n");
        getchar(); return 1;
    }

    printf("[*] game: %s\n", exe);

    // already running?
    DWORD pid = FindProc("Pixel Gun 2.exe");
    if (!pid){
        if (!LaunchGame(exe)){ printf("[!] no pude arrancar el juego\n"); getchar(); return 1; }
        printf("[*] esperando proceso...\n");
        for (int t = 0; t < 120 && !(pid = FindProc("Pixel Gun 2.exe")); t++) Sleep(250);
    }
    if (!pid){ printf("[!] el proceso no aparecio en 30s\n"); getchar(); return 1; }
    printf("[*] proceso Pixel Gun 2.exe pid=%u\n", pid);

    EnableDebugPrivilege();   // needed so PROCESS_ALL_ACCESS grants VM_OPERATION
    HANDLE hp = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!hp){
        printf("[!] no pude abrir el proceso: %u (admin?)\n", GetLastError());
        getchar(); return 1;
    }
    printf("[*] abierto. esperando que cargue el mundo (12s)...\n");
    Sleep(12000);   // let il2cpp/unity boot

    // resolve dll next to THIS exe (survives any working dir / RunAs); name from argv[2] or default
    const char* wantDll = (argc >= 3) ? argv[2] : HACKDLL;
    char dllPath[MAX_PATH];
    {
        HMODULE me = GetModuleHandleA(NULL);
        GetModuleFileNameA(me, dllPath, MAX_PATH);
        char* slash = strrchr(dllPath, '\\');
        if (slash) *(slash+1) = 0; else strcpy(dllPath, ".\\");
        strncat(dllPath, wantDll, sizeof(dllPath) - strlen(dllPath) - 1);
    }
    printf("[*] dll: %s\n", dllPath);

    bool useMap = (argc >= 4 && !_stricmp(argv[3], "map"));
    bool injected = false;
    if (useMap){
        // manual map + run entry
        DWORD entryRva = 0;
        if (ManualMap(hp, dllPath, &entryRva)){
            printf("[*] manual map ok, entry 0x%X\n", entryRva);
            injected = true;   // DllMain ran via the remote thread
        } else {
            printf("[!] manual map fallo.\n");
        }
    } else {
        // remote LoadLibraryA injection (default)
        HMODULE k32 = GetModuleHandleA("kernel32.dll");
        FARPROC pLoadLib = GetProcAddress(k32, "LoadLibraryA");
        SIZE_T len = strlen(dllPath) + 1;
        LPVOID rem = VirtualAllocEx(hp, NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (rem){
            WriteProcessMemory(hp, rem, dllPath, len, NULL);
            HANDLE t = CreateRemoteThread(hp, NULL, 0, (LPTHREAD_START_ROUTINE)pLoadLib, rem, 0, NULL);
            if (t){
                LLOG("[*] CreateRemoteThread ok\n");
                WaitForSingleObject(t, 12000);
                DWORD exitCode = 0;
                GetExitCodeThread(t, &exitCode);
                printf("[*] LoadLibraryA exit=%p (0 = fallo, !=0 = base cargada)\n", (void*)exitCode);
                if (exitCode != 0) injected = true;   // base != 0 means loaded
                CloseHandle(t);
            } else {
                printf("[!] CreateRemoteThread fail %u\n", GetLastError());
            }
            VirtualFreeEx(hp, rem, 0, MEM_RELEASE);
        } else {
            printf("[!] VirtualAllocEx fail %u\n", GetLastError());
        }
    }

    if (injected){
        printf("\n[+] PG2Mod: dll cargada OK. espera el log C:\\pg2\\.dlog\n");
    } else {
        printf("[!] la inyeccion fallo.\n");
    }
    CloseHandle(hp);
    getchar();
    return 0;
}
