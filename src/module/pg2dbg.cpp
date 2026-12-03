// pg2dbg.dll - PG2 IL2CPP SDK dumper v3 (diagnostic). LoadLibrary injectable.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

struct Il2CppDomain; struct Il2CppAssembly; struct Il2CppImage;
struct Il2CppClass;  struct FieldInfo;      struct Il2CppType;

typedef Il2CppAssembly** (*fn_dom_asm)(Il2CppDomain*, size_t*);
typedef Il2CppImage*  (*fn_asm_img)(Il2CppAssembly*);
typedef size_t        (*fn_img_cnt)(Il2CppImage*);
typedef Il2CppClass*  (*fn_img_cls)(Il2CppImage*, size_t);
typedef const char*   (*fn_img_name)(Il2CppImage*);
typedef const char*   (*fn_cls_name)(Il2CppClass*);
typedef const char*   (*fn_cls_ns)(Il2CppClass*);
typedef const Il2CppType* (*fn_field_type)(FieldInfo*);
typedef const char*   (*fn_type_name)(const Il2CppType*);
typedef size_t        (*fn_cls_size)(const Il2CppClass*);
typedef FieldInfo*    (*fn_cls_fields)(Il2CppClass*, void**);
typedef const char*   (*fn_field_name)(FieldInfo*);
typedef size_t        (*fn_field_off)(FieldInfo*);

static HMODULE ga=nullptr;
static HMODULE g_self=nullptr;
static FILE* trace=nullptr;
static void T(const char* s){ if(trace){ fputs(s, trace); fflush(trace);} }

static DWORD WINAPI SdkThread(LPVOID){
    T("thread\n");
    for(int i=0;i<200 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    T(ga?"ga-ok\n":"ga-miss\n");
    auto GA=[&](const char*n){ return ga?(void*)GetProcAddress(ga,n):nullptr; };
    auto dom_asm =(fn_dom_asm) GA("il2cpp_domain_get_assemblies");
    auto asm_img =(fn_asm_img) GA("il2cpp_assembly_get_image");
    auto img_cnt =(fn_img_cnt) GA("il2cpp_image_get_class_count");
    auto img_cls =(fn_img_cls) GA("il2cpp_image_get_class");
    auto img_name=(fn_img_name)GA("il2cpp_image_get_name");
    auto cls_name=(fn_cls_name)GA("il2cpp_class_get_name");
    auto cls_ns  =(fn_cls_ns)  GA("il2cpp_class_get_namespace");
    auto fld_type=(fn_field_type) GA("il2cpp_field_get_type");
    auto type_nm =(fn_type_name) GA("il2cpp_type_get_name");
    auto cls_sz  =(fn_cls_size) GA("il2cpp_class_get_instance_size");
    auto cls_flds=(fn_cls_fields)GA("il2cpp_class_get_fields");
    auto fld_nm  =(fn_field_name)GA("il2cpp_field_get_name");
    auto fld_off =(fn_field_off)GA("il2cpp_field_get_offset");
    char b[256];
    snprintf(b,sizeof b,"res dom=%p cnt=%p fldt=%p typn=%p clssz=%p flds=%p\n",(void*)dom_asm,(void*)img_cnt,(void*)fld_type,(void*)type_nm,(void*)cls_sz,(void*)cls_flds); T(b);
    if(!dom_asm||!asm_img||!img_cnt||!img_cls||!cls_name||!cls_flds||!fld_nm||!fld_off||!fld_type||!type_nm||!cls_sz){ T("RESOLVE_FAIL\n"); return 0; }
    CreateDirectoryA("C:\pg2", nullptr);
    FILE* f=fopen("C:\pg2\.sdk","w");
    snprintf(b,sizeof b,"fopen-sdk=%p\n",(void*)f); T(b);
    if(!f){ T("fopen_fail\n"); return 0; }
    fprintf(f,"PG2 SDK\n");
    size_t count=0; Il2CppAssembly** asms=dom_asm(nullptr,&count);
    fprintf(f,"assemblies: %zu\n",count); fflush(f);
    snprintf(b,sizeof b,"asmcount=%zu\n",count); T(b);
    if(!asms){ fclose(f); return 0; }
    size_t total_cls=0;
    for(size_t a=0;a<count;a++){
        Il2CppImage* img=asm_img(asms[a]); if(!img) continue;
        const char* iname=img_name(img); if(!iname) continue;
        if(strstr(iname,"UnityEngine")||strstr(iname,"Unity.")||strstr(iname,"System.")||
           strstr(iname,"mscorlib")||strstr(iname,"netstandard")||strstr(iname,"Newtonsoft")||
           strstr(iname,"Microsoft")||strstr(iname,"Mono")) continue;
        fprintf(f,"\n[IMAGE] %s\n",iname);
        size_t n=img_cnt(img); if(n>500000) n=500000;
        void* prev=nullptr;
        for(size_t i=0;i<n;i++){
            Il2CppClass* cl=img_cls(img,i);
            if(!cl||cl==(Il2CppClass*)prev) continue; prev=cl;
            const char* cn=cls_name(cl); if(!cn) continue;
            size_t sz=cls_sz(cl);
            fprintf(f,"CLASS %s | ns=[%s] | size=0x%zX\n",cn, cls_ns?cls_ns(cl):"?", sz);
            void* iter=nullptr; FieldInfo* fl=nullptr;
            while((fl=cls_flds(cl,&iter))){
                size_t off=fld_off(fl);
                fprintf(f,"    f 0x%zX : %s = %s\n", off, (type_nm&&fld_type? type_nm(fld_type(fl)):"?"), fld_nm(fl)?fld_nm(fl):"?");
            }
            total_cls++;
        }
        fflush(f);
    }
    fprintf(f,"#TOTAL_CLASSES %zu\n", total_cls);
    T("done\n");
    fclose(f);
    FILE* ok=fopen("C:\pg2\.done","w"); if(ok){fprintf(ok,"done\n");fclose(ok);}
    FreeLibraryAndExitThread(g_self,0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){
        g_self=h; DisableThreadLibraryCalls(h);
        trace=fopen("C:\pg2\v3_trace.log","w");
        T("attach\n");
        CreateThread(nullptr,0,SdkThread,nullptr,0,nullptr);
    }
    return TRUE;
}
