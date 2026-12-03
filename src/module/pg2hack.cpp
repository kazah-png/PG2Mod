// pg2hack.dll - Part 2a: Pixel Gun 2 il2cpp runtime resolver + dumper (READ-ONLY)
// Injects (manual-map ok), resolves GameAssembly il2cpp API, writes runtime class/field
// offsets to C:\pg2\.dlog. No Present hook yet -> no render, minimal crash risk.
// MSVC x64 DLL: cl /nologo /O2 /MT /EHsc /LD pg2hack.cpp /Fe:pg2hack.dll /link advapi32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

typedef void* const* (*fn_domain_get_assemblies)(void*, size_t*);
typedef void*  (*fn_assembly_get_image)(void*);
typedef size_t (*fn_image_get_class_count)(void*);
typedef void*  (*fn_image_get_class)(void*, size_t);
typedef const char* (*fn_image_get_name)(void*);
typedef const char* (*fn_class_get_name)(void*);
typedef const char* (*fn_class_get_namespace)(void*);
typedef void*  (*fn_class_get_fields)(void*, void**);
typedef const char* (*fn_field_get_name)(void*);
typedef size_t (*fn_field_get_offset)(void*);
typedef int    (*fn_field_get_type)(void*);

static fn_domain_get_assemblies p_domA;   // il2cpp_domain_get_assemblies
static fn_assembly_get_image    p_asmImg; // il2cpp_assembly_get_image
static fn_image_get_class_count p_imgCnt; // il2cpp_image_get_class_count
static fn_image_get_class       p_imgCls; // il2cpp_image_get_class
static fn_image_get_name        p_imgName;// il2cpp_image_get_name
static fn_class_get_name        p_clsName;// il2cpp_class_get_name
static fn_class_get_namespace   p_clsNs;  // il2cpp_class_get_namespace
static fn_class_get_fields      p_clsFld; // il2cpp_class_get_fields
static fn_field_get_name        p_fldName;// il2cpp_field_get_name
static fn_field_get_offset      p_fldOff; // il2cpp_field_get_offset
static fn_field_get_type        p_fldType;// il2cpp_field_get_type (returns Il2CppType*)

#define GADDR(n) GetProcAddress(gh, n)
static HMODULE gh = nullptr;
static HMODULE g_self = nullptr;

static bool ResolveApi(){
    gh = GetModuleHandleA("GameAssembly.dll");
    if (!gh){ /* try wait */ for (int i=0;i<200 && !gh;i++){ Sleep(50); gh=GetModuleHandleA("GameAssembly.dll"); } }
    if (!gh) return false;
    p_domA   = (fn_domain_get_assemblies)GADDR("il2cpp_domain_get_assemblies");
    p_asmImg = (fn_assembly_get_image)   GADDR("il2cpp_assembly_get_image");
    p_imgCnt = (fn_image_get_class_count)GADDR("il2cpp_image_get_class_count");
    p_imgCls = (fn_image_get_class)      GADDR("il2cpp_image_get_class");
    p_imgName= (fn_image_get_name)       GADDR("il2cpp_image_get_name");
    p_clsName= (fn_class_get_name)       GADDR("il2cpp_class_get_name");
    p_clsNs  = (fn_class_get_namespace)  GADDR("il2cpp_class_get_namespace");
    p_clsFld = (fn_class_get_fields)     GADDR("il2cpp_class_get_fields");
    p_fldName= (fn_field_get_name)       GADDR("il2cpp_field_get_name");
    p_fldOff = (fn_field_get_offset)     GADDR("il2cpp_field_get_offset");
    p_fldType= (fn_field_get_type)       GADDR("il2cpp_field_get_type");
    return p_domA && p_asmImg && p_imgCnt && p_imgCls && p_clsName && p_clsFld && p_fldName && p_fldOff;
}

static bool Interested(const char* name){
    if (!name) return false;
    const char* pats[] = {
        "Player","Camera","Aim","Health","Weapon","Match","Entity","View","Character",
        "Currency","Economy","Gold","Coin","Gem","Resource","Inventory","Stat","Team",
        "Movement","Controller","Actor","Spawn","Replication","Network","Server","GameManager","Data"
    };
    for (auto& p : pats) if (strstr(name, p)) return true;
    return false;
}

static void DumpClass(FILE* f, void* cl, const char* imageName){
    const char* cn = p_clsName(cl);
    const char* ns = p_clsNs ? p_clsNs(cl) : "";
    fprintf(f, "CLASS %s | ns=[%s] | img=[%s]\n", cn ? cn : "?", ns ? ns : "", imageName ? imageName : "?");
    void* iter = nullptr;
    void* fld = nullptr;
    while ((fld = p_clsFld(cl, &iter)) != nullptr){
        const char* fn = p_fldName(fld);
        size_t off = p_fldOff ? p_fldOff(fld) : (size_t)-1;
        fprintf(f, "    field 0x%llX  %s\n", (unsigned long long)off, fn ? fn : "?");
    }
}

static DWORD WINAPI DumpThread(LPVOID){
    CreateDirectoryA("C:\\pg2", nullptr);
    FILE* f = fopen("C:\\pg2\\.dlog", "w");
    if (!f) return 0;
    fprintf(f, "PG2 il2cpp runtime dump\n");
    fprintf(f, "GameAssembly base=0x%llX\n", (unsigned long long)(uintptr_t)gh);

    size_t count = 0;
    void* const* asmArr = p_domA(nullptr, &count);
    if (asmArr){
        for (size_t a = 0; a < count && a < 64; a++){
            void* img = p_asmImg((void*)asmArr[a]);
            if (!img) continue;
            const char* iname = p_imgName(img);
            if (!iname) continue;
            // focus the game assembly(ies), skip unity/mscorlib noise
            if (strstr(iname, "UnityEngine") || strstr(iname, "System.") ||
                strstr(iname, "mscorlib") || strstr(iname, "Newtonsoft") ||
                strstr(iname, "Microsoft") || strstr(iname, "Firebase") ||
                strstr(iname, "Sentry") ) continue;
            fprintf(f, "\n[IMAGE] %s\n", iname);
            if (!p_imgCnt || !p_imgCls) continue;
            size_t n = p_imgCnt(img);
            if (n > 400000) n = 400000;
            void* prev = nullptr;
            for (size_t i = 0; i < n; i++){
                void* cl = p_imgCls(img, i);
                if (!cl) continue;
                if (cl == prev) continue; prev = cl;
                const char* cn = p_clsName(cl);
                if (Interested(cn)){
                    DumpClass(f, cl, iname);
                }
            }
        }
    }
    fclose(f);
    // signal ready via a file the loader checks
    FILE* ok = fopen("C:\\pg2\\.done", "w");
    if (ok){ fprintf(ok, "done\n"); fclose(ok); }
    FreeLibraryAndExitThread(g_self, 0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID){
    if (reason == DLL_PROCESS_ATTACH){
        g_self = h;
        DisableThreadLibraryCalls(h);
        CreateThread(nullptr, 0, DumpThread, nullptr, 0, nullptr);
    }
    return TRUE;
}
