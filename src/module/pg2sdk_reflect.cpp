// pg2sdk_reflect.cpp - PG2 IL2CPP SDK dumper for the orelia REFLECTIVE loader.
// Exports reflective_loader; does the whole dump with Win32 I/O only (no CRT), so it
// works when the injector skips DllMain/CRT init. Writes C:\pg2\.sdk
// MSVC x64 DLL: cl /O2 /MT /EHsc /LD pg2sdk_reflect.cpp /Fe:pg2sdk_reflect.dll /link advapi32.lib
#include <windows.h>
#include <cstdint>
#include <cstring>

typedef void* const* (*fn_dom_asm)(void*, size_t*);
typedef void*  (*fn_asm_img)(void*);
typedef size_t (*fn_img_cnt)(void*);
typedef void*  (*fn_img_cls)(void*, size_t);
typedef const char* (*fn_img_name)(void*);
typedef const char* (*fn_cls_name)(void*);
typedef const char* (*fn_cls_ns)(void*);
typedef const void* (*fn_field_type)(void*);
typedef const char* (*fn_type_name)(const void*);
typedef size_t (*fn_cls_size)(const void*);
typedef void*  (*fn_cls_fields)(void*, void**);
typedef const char* (*fn_field_name)(void*);
typedef size_t (*fn_field_off)(void*);

static HMODULE ga=0;
static const char* T(const void* t, fn_type_name tn){ static char b[512]; const char* s=tn?tn(t):0; if(!s)return"?"; unsigned i=0; while(s[i]&&i<510){b[i]=s[i];i++;} b[i]=0; return b; }

extern "C" __declspec(dllexport) int reflective_loader(void* data){
    (void)data;
    for(int i=0;i<200&&!ga;i++) Sleep(50);
    ga=GetModuleHandleA("GameAssembly.dll");
    if(!ga) return -1;

    auto GA=[&](const char*n){return (void*)GetProcAddress(ga,n);};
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
    auto fld_off =(fn_field_off) GA("il2cpp_field_get_offset");
    if(!dom_asm||!asm_img||!img_cnt||!img_cls||!cls_name||!cls_flds||!fld_nm||!fld_off||!fld_type||!type_nm||!cls_sz) return -2;

    CreateDirectoryA("C:\pg2", 0);
    HANDLE fh=CreateFileA("C:\pg2\.sdk", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if(fh==INVALID_HANDLE_VALUE) return -3;
    char buf[65536]; DWORD off=0;
    auto wrt=[&](const char* s){ size_t n=strlen(s); while(off+n>=sizeof(buf)){ DWORD w=0; WriteFile(fh,buf,off,&w,0); off=0; } memcpy(buf+off,s,n); off+=(DWORD)n; };
    char tmp[1024];
    wrt("PG2 reflect sdk\n");
    size_t count=0; void* const* asms = dom_asm(0,&count);
    if(!asms){ CloseHandle(fh); return -4; }
    for(size_t a=0;a<count;a++){
        void* img=asm_img(asms[a]); if(!img) continue;
        const char* in=img_name(img); if(!in) continue;
        if(strstr(in,"UnityEngine")||strstr(in,"Unity.")||strstr(in,"System.")||strstr(in,"mscorlib")||strstr(in,"netstandard")||strstr(in,"Newtonsoft")||strstr(in,"Microsoft")||strstr(in,"Mono")) continue;
        wsprintfA(tmp,"\n[IMAGE] %s\n",in); wrt(tmp);
        size_t n=img_cnt(img); if(n>500000) n=500000;
        void* prev=0;
        for(size_t i=0;i<n;i++){
            void* cl=img_cls(img,i); if(!cl||cl==prev) continue; prev=cl;
            const char* cn=cls_name(cl); if(!cn) continue;
            size_t sz=cls_sz?cls_sz(cl):0;
            wsprintfA(tmp,"CLASS %s | ns=[%s] | size=0x%zX\n",cn, cls_ns?cls_ns(cl):"?", sz); wrt(tmp);
            void* it=0; void* fl=0;
            while((fl=cls_flds(cl,&it))){
                size_t fo=fld_off(fl);
                const void* ft=fld_type?fld_type(fl):0;
                wsprintfA(tmp,"    f 0x%zX : %s = %s\n", fo, T(ft,type_nm), fld_nm(fl)?fld_nm(fl):"?"); wrt(tmp);
            }
        }
    }
    DWORD w=0; WriteFile(fh,buf,off,&w,0); CloseHandle(fh);
    return 0;
}
