// pg2sdk.cpp - Pixel Gun 2 IL2CPP SDK dumper (READ-ONLY). LoadLibrary injectable.
// v2: full classes + field types + class sizes. MSVC x64:
//   cl /O2 /MT /EHsc /LD pg2sdk.cpp /Fe:pg2sdk.dll /link advapi32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

struct Il2CppDomain; struct Il2CppAssembly; struct Il2CppImage;
struct Il2CppClass;  struct FieldInfo;      struct Il2CppType;
struct Il2CppGenericParameter; struct MethodInfo;

typedef Il2CppAssembly** (*fn_dom_asm)(Il2CppDomain*, size_t*);
typedef Il2CppImage*  (*fn_asm_img)(Il2CppAssembly*);
typedef size_t        (*fn_img_cnt)(Il2CppImage*);
typedef Il2CppClass*  (*fn_img_cls)(Il2CppImage*, size_t);
typedef const char*   (*fn_img_name)(Il2CppImage*);
typedef const char*   (*fn_cls_name)(Il2CppClass*);
typedef const char*   (*fn_cls_ns)(Il2CppClass*);
typedef const Il2CppType* (*fn_field_type)(FieldInfo*);
typedef const char*   (*fn_type_name)(const Il2CppType*);
typedef Il2CppClass*  (*fn_field_parent)(const FieldInfo*);
typedef size_t        (*fn_cls_size)(const Il2CppClass*);
typedef FieldInfo*    (*fn_cls_fields)(Il2CppClass*, void**);
typedef const char*   (*fn_field_name)(FieldInfo*);
typedef size_t        (*fn_field_off)(FieldInfo*);
typedef const Il2CppType* (*fn_field_get_class)(FieldInfo*);

static HMODULE ga=nullptr;
static HMODULE g_self=nullptr;

// stage marker (append) so we can see how far a given injection vector runs
static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.sdkstage",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); WriteFile(hf,"\r\n",2,&w,0);
    FlushFileBuffers(hf); CloseHandle(hf);
}

static const char* Fname(const Il2CppType* t, fn_type_name tn){
    static char buf[512];
    if(!t||!tn) return "?";
    const char* s=tn(t); if(!s) return "?";
    strncpy(buf,s,511); buf[511]=0; return buf;
}

static DWORD WINAPI SdkThread(LPVOID){
    stg("T: sdkthread entered");
    for(int i=0;i<200 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    stg(!ga ? "T: gameassembly NOT FOUND" : "T: gameassembly ok");
    CreateDirectoryA("C:\pg2", nullptr);
    FILE* f=fopen("C:\pg2\.sdk","w");
    if(!f){ stg("X: fopen FAIL"); return 0; }
    stg("X: sdk file opened");
    fprintf(f,"PG2 il2cpp SDK dump\nGameAssembly base=0x%llX\n\n",(unsigned long long)(uintptr_t)ga);

    auto GA=[&](const char*n){ return (void*)GetProcAddress(ga,n); };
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

    stg("X: api resolved");
    const char* miss[] = { !dom_asm?"dom_asm":0, !asm_img?"asm_img":0, !img_cnt?"img_cnt":0,
        !img_cls?"img_cls":0, !img_name?"img_name":0, !cls_name?"cls_name":0,
        !cls_flds?"cls_flds":0, !fld_nm?"fld_nm":0, !fld_off?"fld_off":0,
        !fld_type?"fld_type":0, !type_nm?"type_nm":0, !cls_sz?"cls_sz":0, 0 };
    for(int i=0;miss[i];i++){ fprintf(f,"MISSING: %s\n",miss[i]); }
    fprintf(f,"api: dom=%p imgcnt=%p imgcl=%p fldt=%p typn=%p clssz=%p\n",
        (void*)dom_asm,(void*)img_cnt,(void*)img_cls,(void*)fld_type,(void*)type_nm,(void*)cls_sz); fflush(f);
    if(!dom_asm||!asm_img||!img_cnt||!img_cls||!cls_name){
        stg("X: CORE RESOLVE FAIL");
        fprintf(f,"RESOLVE FAIL\n"); fclose(f); FILE*d=fopen("C:\pg2\.done","w"); if(d){fprintf(d,"fail\n");fclose(d);} return 0; }

    size_t count=0; Il2CppAssembly** asms=dom_asm(nullptr,&count);
    fprintf(f,"assemblies: %zu\n",count); fflush(f); stg("X: get_assemblies done");
    if(!asms){ stg("X: assemblies null"); fclose(f); return 0; }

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
                const Il2CppType* ft=fld_type?fld_type(fl):nullptr;
                fprintf(f,"    f 0x%zX : %s = %s\n", off, Fname(ft,type_nm), fld_nm(fl)?fld_nm(fl):"?");
            }
        }
        fflush(f);
    }
    fclose(f);
    FILE* ok=fopen("C:\pg2\.done","w"); if(ok){fprintf(ok,"done\n");fclose(ok);}
    FreeLibraryAndExitThread(g_self,0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ stg("D: DllMain attach"); g_self=h; DisableThreadLibraryCalls(h); CreateThread(nullptr,0,SdkThread,nullptr,0,nullptr); }
    return TRUE;
}
