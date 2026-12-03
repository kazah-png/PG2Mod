// pg2run2.cpp - correct IL2CPP external-thread usage: il2cpp_thread_attach FIRST,
// then metadata + static-field reads. Every working il2cpp cheat attaches its native
// thread to the runtime; calling runtime functions from a bare thread faults. SEH guarded.
// MSVC: cl /O2 /MT /EHa /LD pg2run2.cpp /Fe:pg2run2.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static HMODULE ga=nullptr;

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.run2",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_BEGIN); SetEndOfFile(hf);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

int do_run(void){
    stg("S0: thread entered do_run");
    for(int i=0;i<300 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("no gameassembly"); return 1; }

    // --- the missing piece: attach this thread to the il2cpp runtime ---
    typedef void* (*fn_domain_get)(void);
    typedef void* (*fn_thread_attach)(void*);
    stg("S1: waiting ga done");
    auto dg  = (fn_domain_get)GetProcAddress(ga,"il2cpp_domain_get");
    auto ta  = (fn_thread_attach)GetProcAddress(ga,"il2cpp_thread_attach");
    if(!dg||!ta){ stg("no domain/thread_attach export"); return 1; }
    stg("S2: calling domain_get");
    void* domain = dg();
    stg("S3: domain_get returned");
    if(!domain){ stg("no domain"); return 1; }
    stg("S4: calling thread_attach");
    void* thr = ta(domain);
    stg("S5: thread_attach returned");
    (void)thr;

    // now metadata + static read
    typedef void*  (*fn_open_asm)(void*, const char*);
    typedef void*  (*fn_cls_from)(void*, const char*, const char*);
    typedef void*  (*fn_cls_fields)(void*, void**);
    typedef const char* (*fn_field_name)(void*);
    typedef void   (*fn_field_static_get)(void*, void*);
    auto op=(fn_open_asm)GetProcAddress(ga,"il2cpp_domain_assembly_open");
    auto cf=(fn_cls_from)GetProcAddress(ga,"il2cpp_class_from_name");
    auto fl=(fn_cls_fields)GetProcAddress(ga,"il2cpp_class_get_fields");
    auto fnm=(fn_field_name)GetProcAddress(ga,"il2cpp_field_get_name");
    auto fsg=(fn_field_static_get)GetProcAddress(ga,"il2cpp_field_static_get_value");
    if(!op||!cf||!fl||!fnm||!fsg){ stg("run api missing"); return 1; }

    void* fusion=op(domain,"Fusion.Runtime"); if(!fusion){ stg("no Fusion image"); return 1; }
    void* nr=cf(fusion,"Fusion","NetworkRunner"); if(!nr){ stg("no NetworkRunner class"); return 1; }

    void* iter=nullptr; void* fld=nullptr; void* instField=nullptr;
    while((fld=fl(nr,&iter))){
        const char* nm=fnm(fld); if(nm && strcmp(nm,"Instances")==0){ instField=fld; break; }
    }
    if(!instField){ stg("no Instances field"); return 1; }

    uintptr_t value=0;
    fsg(instField,&value);   // now safe (thread attached)
    char buf[160];
    sprintf_s(buf,sizeof(buf),"Runner.Instances static=0x%llX\n",(unsigned long long)value);
    stg(buf);
    if(!value){ stg("Instances NULL (not in a networked match)"); return 0; }

    size_t size=0; SIZE_T rd=0;
    ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(value+0x18),&size,sizeof(size),&rd);
    uintptr_t items=0;
    ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(value+0x10),&items,sizeof(items),&rd);
    sprintf_s(buf,sizeof(buf),"Instances size=%zu items=0x%llX\n",size,(unsigned long long)items);
    stg(buf);
    for(unsigned i=0;i<size && i<16;i++){
        uintptr_t runner=0;
        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(items+i*8),&runner,sizeof(runner),&rd);
        sprintf_s(buf,sizeof(buf),"  runner[%u]=0x%llX\n",i,(unsigned long long)runner);
        stg(buf);
    }
    return 0;
}

static DWORD WINAPI RunThread(LPVOID){
    __try { return (DWORD)do_run(); }
    __except(EXCEPTION_EXECUTE_HANDLER){ stg("EX: SEH fault captured"); return 99; }
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,RunThread,nullptr,0,nullptr); }
    return TRUE;
}
