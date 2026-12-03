// pg2cheat.cpp - Pixel Gun 2 in-process cheat foundation (LoadLibrary injectable).
// v1: stable heartbeat + light il2cpp resolution. NOT a full assembly walk (that
// crashed the game). Confirms in-process execution is stable before layering ESP.
// MSVC x64: cl /O2 /MT /EHsc /LD pg2cheat.cpp /Fe:pg2cheat.dll /link advapi32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static HMODULE ga = nullptr;

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.cheatlive",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_BEGIN);
    SetEndOfFile(hf);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

static DWORD WINAPI CheatThread(LPVOID){
    // wait for GameAssembly
    for(int i=0;i<200 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("no gameassembly"); return 1; }

    // light, safe: resolve a couple core exports and read assembly count only.
    typedef void* const* (*fn_dom_asm)(void*, size_t*);
    auto dom_asm = (fn_dom_asm)GetProcAddress(ga,"il2cpp_domain_get_assemblies");
    size_t count = 0;
    if(dom_asm){ dom_asm(nullptr,&count); }

    char buf[256];
    for(int loop=1;;loop++){
        wsprintfA(buf,"ALIVE loop=%d asmCount=%zu\n", loop, count);
        stg(buf);
        Sleep(1000);
        if(loop>300) break; // ~5 min cap
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){
        DisableThreadLibraryCalls(h);
        CreateThread(nullptr,0,CheatThread,nullptr,0,nullptr);
    }
    return TRUE;
}
