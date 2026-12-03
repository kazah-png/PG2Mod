// pg2run.cpp - read Fusion NetworkRunner.Instances via il2cpp metadata/static fields.
// Tries il2cpp_field_static_get_value (safe-ish metadata read, NOT an instance icall).
// If the runtime call faults, the process exits — so this is a guarded, ONE-step probe.
// MSVC x64: cl /O2 /MT /EHsc /LD pg2run.cpp /Fe:pg2run.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static HMODULE ga=nullptr;
static __declspec(noinline) void crash_guard(void){
    // placeholder; real guard is __try in main thread
}
static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.run",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_BEGIN); SetEndOfFile(hf);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

typedef void*   (*fn_open_asm)(void*, const char*);
typedef void*   (*fn_cls_from)(void*, const char*, const char*);
typedef void*   (*fn_cls_fields)(void*, void**);
typedef const char* (*fn_field_name)(void*);
typedef size_t  (*fn_field_off)(void*);
typedef void    (*fn_field_static_get)(void*, void*);
typedef void    (*fn_dom)(void*);

int do_run(void){
    for(int i=0;i<300 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("no gameassembly"); return 1; }

    auto op=(fn_open_asm)GetProcAddress(ga,"il2cpp_domain_assembly_open");
    auto cf=(fn_cls_from)GetProcAddress(ga,"il2cpp_class_from_name");
    auto fl=(fn_cls_fields)GetProcAddress(ga,"il2cpp_class_get_fields");
    auto fnm=(fn_field_name)GetProcAddress(ga,"il2cpp_field_get_name");
    auto fsg=(fn_field_static_get)GetProcAddress(ga,"il2cpp_field_static_get_value");
    if(!op||!cf||!fl||!fnm||!fsg){ stg("run api missing"); return 1; }

    void* fusion = op(nullptr,"Fusion.Runtime"); if(!fusion){ stg("no Fusion image"); return 1; }
    void* nrClass = cf(fusion,"Fusion","NetworkRunner"); if(!nrClass){ stg("no NetworkRunner class"); return 1; }

    // walk fields to find "Instances"
    void* iter=nullptr;
    void* fld=nullptr;
    const char* want="Instances";
    void* instField=nullptr; size_t off=0;
    while((fld=fl(nrClass,&iter))){
        const char* nm=fnm(fld); if(!nm) continue;
        if(strcmp(nm,want)==0){ instField=fld; break; }
    }
    if(!instField){ stg("no Instances field"); return 1; }

    // read static value into a pointer-sized buffer (reference field)
    uintptr_t value=0;
    fsg(instField,&value);
    char buf[160];
    sprintf_s(buf,sizeof(buf),"Runner.Instances static value=0x%llX\n",(unsigned long long)value);
    stg(buf);
    if(!value){ stg("Instances NULL (no runner yet)"); return 0; }

    // Instances is likely a List<NetworkRunner>; read its _size at +0x18 and _items at +0x10
    size_t size=0; SIZE_T rd=0;
    ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(value+0x18),&size,sizeof(size),&rd);
    uintptr_t items=0;
    ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(value+0x10),&items,sizeof(items),&rd);
    sprintf_s(buf,sizeof(buf),"Instances size=%zu items=0x%llX\n",size,(unsigned long long)items);
    stg(buf);

    for(unsigned i=0;i<size && i<32;i++){
        uintptr_t runner=0;
        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(items+i*8),&runner,sizeof(runner),&rd);
        sprintf_s(buf,sizeof(buf),"  runner[%u]=0x%llX\n",i,(unsigned long long)runner);
        stg(buf);
    }
    return 0;
}

static DWORD WINAPI RunThread(LPVOID){
    __try { return (DWORD)do_run(); }
    __except(EXCEPTION_EXECUTE_HANDLER){ stg("EX: SEH fault captured (il2cpp call crashed)"); return 99; }
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,RunThread,nullptr,0,nullptr); }
    return TRUE;
}
