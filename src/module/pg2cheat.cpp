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

    // light, safe: resolve core exports and read assembly names only (no class walk).
    typedef void* const* (*fn_dom_asm)(void*, size_t*);
    typedef void*  (*fn_asm_img)(void*);
    typedef const char* (*fn_img_name)(void*);
    auto dom_asm  = (fn_dom_asm)GetProcAddress(ga,"il2cpp_domain_get_assemblies");
    auto asm_img  = (fn_asm_img)GetProcAddress(ga,"il2cpp_assembly_get_image");
    auto img_name = (fn_img_name)GetProcAddress(ga,"il2cpp_image_get_name");
    size_t count = 0;
    void* const* asms = dom_asm ? dom_asm(nullptr,&count) : nullptr;
    if(asms && asm_img && img_name){
        HANDLE af=CreateFileA("C:\\pg2\\.assemblies",GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
        if(af!=INVALID_HANDLE_VALUE){
            char b[520]; DWORD w=0;
            for(size_t a=0;a<count && a<260;a++){
                void* img=asm_img(asms[a]); const char* nm=img?img_name(img):"?";
                wsprintfA(b,"%u: %s\r\n",(unsigned)a,nm?nm:"?"); WriteFile(af,b,(DWORD)strlen(b),&w,0);
            }
            CloseHandle(af);
        }
    }

    // --- scan only networking/game assemblies (names only) for entity classes ---
    typedef size_t (*fn_img_cnt)(void*);
    typedef void*  (*fn_img_cls)(void*, size_t);
    typedef const char* (*fn_cls_name)(void*);
    typedef const char* (*fn_cls_ns)(void*);
    auto img_cnt =(fn_img_cnt)GetProcAddress(ga,"il2cpp_image_get_class_count");
    auto img_cls =(fn_img_cls)GetProcAddress(ga,"il2cpp_image_get_class");
    auto cls_name=(fn_cls_name)GetProcAddress(ga,"il2cpp_class_get_name");
    auto cls_ns  =(fn_cls_ns)GetProcAddress(ga,"il2cpp_class_get_namespace");
    if(asms && asm_img && img_cnt && img_cls && cls_name){
        HANDLE cf=CreateFileA("C:\\pg2\\.classes",GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
        if(cf!=INVALID_HANDLE_VALUE){
            DWORD total=0; char b[520]; DWORD w=0;
            for(size_t a=0;a<count;a++){
                void* img=asm_img(asms[a]); const char* nm=img?img_name(img):"?";
                if(!nm) continue;
                // interesting game/network images only
                if(!(strstr(nm,"Assembly-CSharp")||strstr(nm,"Fusion")||strstr(nm,"Photon")||
                     strstr(nm,"Voxel")||strstr(nm,"GameLift")||strstr(nm,"Networking"))) continue;
                size_t n=img_cnt(img); if(n>600000) n=600000;
                for(size_t i=0;i<n;i++){
                    void* cl=img_cls(img,i); if(!cl) continue;
                    const char* cn=cls_name(cl); if(!cn) continue;
                    if(!(strstr(cn,"Player")||strstr(cn,"Network")||strstr(cn,"Character")||
                         strstr(cn,"Entity")||strstr(cn,"Behaviour")||strstr(cn,"Weapon")||
                         strstr(cn,"Enemy")||strstr(cn,"Health")||strstr(cn,"Actor"))) continue;
                    char tag[160]; strncpy(tag,nm,150); tag[150]=0;
                    wsprintfA(b,"[%s] %s ns=[%s]\r\n",tag,cn, cls_ns?cls_ns(cl):"");
                    WriteFile(cf,b,(DWORD)strlen(b),&w,0); if(total++>200000) break;
                }
                if(total>200000) break;
            }
            CloseHandle(cf);
        }
    }

    char buf[256];
    for(int loop=1;;loop++){
        wsprintfA(buf,"ALIVE loop=%d asmCount=%u\n", loop, (unsigned)count);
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
