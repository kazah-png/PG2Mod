// pg2run5.cpp - minimal. No SEH, no /EHa (matches working pg2cheat). Same body.
// Determines whether the "EX" earlier was an SEH artifact or a real early fault.
// MSVC: cl /O2 /MT /EHsc /LD pg2run5.cpp /Fe:pg2run5.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static HMODULE ga=nullptr;

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.run5",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_BEGIN); SetEndOfFile(hf);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

static DWORD WINAPI RunThread(LPVOID){
    stg("A: entered thread");
    for(int i=0;i<300 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    stg(ga?"B: ga ok":"B: no ga");
    typedef void* (*fn_domain_get)(void);
    auto dg=(fn_domain_get)GetProcAddress(ga,"il2cpp_domain_get");
    stg("C: exported");
    void* domain=dg();
    stg(domain?"D: domain":"D: no domain");
    typedef void* (*fn_thread_attach)(void*);
    auto ta=(fn_thread_attach)GetProcAddress(ga,"il2cpp_thread_attach");
    void* thr=ta(domain);
    stg("E: attached"); (void)thr;

    typedef void*  (*fn_open_asm)(void*, const char*);
    typedef size_t (*fn_img_cnt)(void*);
    typedef void*  (*fn_img_cls)(void*, size_t);
    typedef const char* (*fn_cls_name)(void*);
    typedef void*  (*fn_cls_fields)(void*, void**);
    typedef const char* (*fn_field_name)(void*);
    typedef size_t (*fn_field_off)(void*);
    typedef void   (*fn_field_static_get)(void*, void*);
    auto op=(fn_open_asm)GetProcAddress(ga,"il2cpp_domain_assembly_open");
    auto icnt=(fn_img_cnt)GetProcAddress(ga,"il2cpp_image_get_class_count");
    auto icls=(fn_img_cls)GetProcAddress(ga,"il2cpp_image_get_class");
    auto clsn=(fn_cls_name)GetProcAddress(ga,"il2cpp_class_get_name");
    auto fl=(fn_cls_fields)GetProcAddress(ga,"il2cpp_class_get_fields");
    auto fnm=(fn_field_name)GetProcAddress(ga,"il2cpp_field_get_name");
    auto foff=(fn_field_off)GetProcAddress(ga,"il2cpp_field_get_offset");
    auto fsg=(fn_field_static_get)GetProcAddress(ga,"il2cpp_field_static_get_value");
    stg(op&&icnt&&icls&&clsn&&fl&&fnm&&fsg?"F: api ok":"F: api missing");
    if(op&&icnt&&icls&&clsn&&fl&&fnm&&fsg){
        void* fusion=op(domain,"Fusion.Runtime");
        stg(fusion?"G: fusion image":"G: no fusion image");
        if(fusion){
            void* nr=nullptr;
            size_t n=icnt(fusion); if(n>600000) n=600000;
            for(size_t i=0;i<n;i++){
                void* c=icls(fusion,i); if(!c) continue;
                const char* cn=clsn(c); if(cn&&strcmp(cn,"NetworkRunner")==0){ nr=c; break; }
            }
            stg(nr?"H: nr class":"H: no nr class by name");
            if(nr){
                void* it=nullptr; void* fld=nullptr; void* instF=nullptr;
                while((fld=fl(nr,&it))){ const char*nm=fnm(fld); if(nm&&strcmp(nm,"Instances")==0){instF=fld;break;} }
                stg(instF?"I: Instances field":"I: no Instances field");
                if(instF){
                    uintptr_t val=0;
                    fsg(instF,&val);
                    char b[160];
                    sprintf_s(b,sizeof(b),"J: Instances=0x%llX\n",(unsigned long long)val);
                    stg(b);
                    if(val){
                        size_t size=0; SIZE_T rd=0; uintptr_t items=0;
                        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(val+0x18),&size,sizeof(size),&rd);
                        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(val+0x10),&items,sizeof(items),&rd);
                        sprintf_s(b,sizeof(b),"K: size=%zu items=0x%llX\n",size,(unsigned long long)items);
                        stg(b);
                        for(unsigned i=0;i<size&&i<16;i++){
                            uintptr_t r=0;
                            ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(items+i*8),&r,sizeof(r),&rd);
                            sprintf_s(b,sizeof(b),"  runner[%u]=0x%llX\n",i,(unsigned long long)r);
                            stg(b);
                        }
                    }
                }
            }
        }
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,RunThread,nullptr,0,nullptr); }
    return TRUE;
}
