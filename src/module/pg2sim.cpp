// pg2sim.cpp - external metadata dump of Fusion Simulation * classes (field names+offsets)
// to locate the field that holds the network object collection.
// MSVC: cl /O2 /MT /EHsc /LD pg2sim.cpp /Fe:pg2sim.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static HMODULE ga=nullptr;
static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.sim",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

static DWORD WINAPI SimThread(LPVOID){
    for(int i=0;i<300 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("no gameassembly\n"); return 1; }
    typedef void* const* (*fn_dom_asm)(void*, size_t*);
    typedef void*  (*fn_asm_img)(void*);
    typedef size_t (*fn_img_cnt)(void*);
    typedef void*  (*fn_img_cls)(void*, size_t);
    typedef const char* (*fn_cls_name)(void*);
    typedef const char* (*fn_cls_ns)(void*);
    typedef void*  (*fn_cls_fields)(void*, void**);
    typedef const char* (*fn_field_name)(void*);
    typedef size_t (*fn_field_off)(void*);
    typedef const char* (*fn_img_name)(void*);
    auto dasms=(fn_dom_asm)GetProcAddress(ga,"il2cpp_domain_get_assemblies");
    auto aimg =(fn_asm_img)GetProcAddress(ga,"il2cpp_assembly_get_image");
    auto icnt =(fn_img_cnt)GetProcAddress(ga,"il2cpp_image_get_class_count");
    auto icls =(fn_img_cls)GetProcAddress(ga,"il2cpp_image_get_class");
    auto clsn =(fn_cls_name)GetProcAddress(ga,"il2cpp_class_get_name");
    auto clsns=(fn_cls_ns)GetProcAddress(ga,"il2cpp_class_get_namespace");
    auto cfl  =(fn_cls_fields)GetProcAddress(ga,"il2cpp_class_get_fields");
    auto fnm  =(fn_field_name)GetProcAddress(ga,"il2cpp_field_get_name");
    auto foff =(fn_field_off)GetProcAddress(ga,"il2cpp_field_get_offset");
    auto iname=(fn_img_name)GetProcAddress(ga,"il2cpp_image_get_name");
    if(!dasms||!aimg||!icnt||!icls||!clsn||!cfl||!fnm||!foff||!iname){ stg("api missing\n"); return 1; }

    size_t n=0; void* const* asms=(void* const*)dasms(nullptr,&n);
    void* fusion=nullptr;
    for(size_t a=0;a<n;a++){ void* img=aimg(asms[a]); const char* in=img?iname(img):""; if(in&&strstr(in,"Fusion.Runtime")){fusion=img;break;} }
    if(!fusion){ stg("no fusion image\n"); return 1; }

    char b[160];
    size_t cn=icnt(fusion); if(cn>600000) cn=600000;
    int shown=0;
    for(size_t i=0;i<cn && shown<60;i++){
        void* c=icls(fusion,i); if(!c) continue;
        const char* nm=clsn(c); if(!nm) continue;
        if(!(strstr(nm,"Simulation"))) continue;   // class name contains Simulation
        const char* ns=clsns?clsns(c):"";
        sprintf_s(b,sizeof(b),"\n== CLASS %s ns=[%s] ==\n",nm,ns?ns:""); stg(b);
        void* it=nullptr; void* fld=nullptr;
        while((fld=cfl(c,&it))){
            const char*f=fnm(fld); size_t off=foff(fld);
            sprintf_s(b,sizeof(b),"  +0x%zX : %s\n",off,f?f:"?"); stg(b);
        }
        shown++;
    }
    stg("done\n");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,SimThread,nullptr,0,nullptr); }
    return TRUE;
}
