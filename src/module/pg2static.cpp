// pg2static.cpp - FULLY-EXTERNAL static-field reader. Finds NetworkRunner class via
// safe metadata (image/class iteration), locates Il2CppClass::static_fields by
// scanning the class object for a pointer whose +0x20 slot reads as a List<> object,
// then reads the runner list purely by memory. No game-thread, no field_static_get_value.
// MSVC: cl /O2 /MT /EHsc /LD pg2static.cpp /Fe:pg2static.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static HMODULE ga=nullptr;

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.static",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

static bool read8(uintptr_t a, void* out, size_t n){
    SIZE_T r=0;
    return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)a,out,n,&r)&&r==n;
}

// is `obj` a plausible List<T> (vtable ok, int32 size@+0x18 small, items ptr@+0x10)?
static bool like_list(uintptr_t obj){
    if(!obj||obj<0x10000) return false;
    int32_t sz=0; uintptr_t its=0, vt=0;
    if(!read8(obj,&vt,8)) return false;
    if(read8(obj+0x18,&sz,4) && read8(obj+0x10,&its,8)){
        return sz>=0 && sz<4096 && its>0x10000 && !(its&0x7);
    }
    return false;
}

static DWORD WINAPI StaticThread(LPVOID){
    for(int i=0;i<300 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("no gameassembly\n"); return 1; }

    typedef void* const* (*fn_dom_asm)(void*, size_t*);
    typedef void*  (*fn_asm_img)(void*);
    typedef size_t (*fn_img_cnt)(void*);
    typedef void*  (*fn_img_cls)(void*, size_t);
    typedef const char* (*fn_cls_name)(void*);
    typedef const char* (*fn_img_name)(void*);
    auto dasms=(fn_dom_asm)GetProcAddress(ga,"il2cpp_domain_get_assemblies");
    auto aimg =(fn_asm_img)GetProcAddress(ga,"il2cpp_assembly_get_image");
    auto icnt =(fn_img_cnt)GetProcAddress(ga,"il2cpp_image_get_class_count");
    auto icls =(fn_img_cls)GetProcAddress(ga,"il2cpp_image_get_class");
    auto clsn =(fn_cls_name)GetProcAddress(ga,"il2cpp_class_get_name");
    auto iname=(fn_img_name)GetProcAddress(ga,"il2cpp_image_get_name");
    if(!dasms||!aimg||!icnt||!icls||!clsn||!iname){ stg("api missing\n"); return 1; }

    size_t n=0; void* const* asms=(void* const*)dasms(nullptr,&n);
    void* fusion=nullptr;
    for(size_t a=0;a<n;a++){ void* img=aimg(asms[a]); const char* in=img?iname(img):""; if(in&&strstr(in,"Fusion.Runtime")){fusion=img;break;} }
    if(!fusion){ stg("no fusion image\n"); return 1; }

    void* nr=nullptr;
    size_t cn=icnt(fusion); if(cn>600000) cn=600000;
    for(size_t i=0;i<cn;i++){ void* c=icls(fusion,i); if(!c)continue; const char* nm=clsn(c); if(nm&&strcmp(nm,"NetworkRunner")==0){nr=c;break;} }
    if(!nr){ stg("no NetworkRunner class\n"); return 1; }
    stg("NetworkRunner class found\n");

    char b[200];
    // scan the Il2CppClass object for a static_fields pointer: a ptr Q such that
    // *(Q+0x20) [the _instances field] is a List-like object
    uintptr_t sf=0, instVal=0;
    for(int ofs=0; ofs<0x300; ofs+=8){
        uintptr_t Q=0;
        if(!read8((uintptr_t)nr+ofs,&Q,8)) continue;
        if(Q<0x10000 || (Q&7)) continue;
        uintptr_t v=0;
        if(read8(Q+0x20,&v,8)){
            if(like_list(v)){ sf=Q; instVal=v; sprintf_s(b,sizeof(b),"static_fields@class+%X =0x%llX ; _instances list=0x%llX\n",ofs,(unsigned long long)Q,(unsigned long long)v); stg(b); break; }
        }
    }
    if(!sf){ stg("static_fields not auto-located\n"); return 1; }

    // read the _instances List<NetworkRunner>
    int32_t sz=0; uintptr_t items=0;
    read8(instVal+0x18,&sz,4); read8(instVal+0x10,&items,8);
    sprintf_s(b,sizeof(b),"List size=%d items=0x%llX\n",sz,(unsigned long long)items); stg(b);
    uintptr_t runner=0;
    if(read8(items+0x20,&runner,8)){ sprintf_s(b,sizeof(b),"  runner=0x%llX\n",(unsigned long long)runner); stg(b); }
    if(!runner){ stg("no runner\n"); return 1; }

    // runner._simulation at +0x58
    uintptr_t sim=0; read8(runner+0x58,&sim,8);
    sprintf_s(b,sizeof(b),"runner._simulation(+0x58)=0x%llX\n",(unsigned long long)sim); stg(b);
    if(!sim) return 1;

    // scan Simulation pointer fields for List-shaped objects (the network-object list)
    for(int i=0;i<48;i++){
        uintptr_t p=0;
        if(!read8(sim+i*8,&p,8)) continue;
        if(p<0x10000 || (p&7)) continue;
        if(like_list(p)){
            int32_t osz=0; uintptr_t oits=0;
            read8(p+0x18,&osz,4); read8(p+0x10,&oits,8);
            sprintf_s(b,sizeof(b),"NETLIST? sim+0x%02X list=0x%llX size=%d items=0x%llX\n",i*8,(unsigned long long)p,osz,(unsigned long long)oits); stg(b);
            // dump a few object pointers and their first bytes
            for(int j=0;j<osz&&j<6;j++){
                uintptr_t o=0;
                if(read8(oits+0x20+j*8,&o,8) && o>0x10000){
                    uint64_t hdr[4]={0}; read8(o,hdr,32);
                    sprintf_s(b,sizeof(b),"    obj[%d]=0x%llX hdr=[0x%llX,0x%llX,0x%llX,0x%llX]\n",j,(unsigned long long)o,(unsigned long long)hdr[0],(unsigned long long)hdr[1],(unsigned long long)hdr[2],(unsigned long long)hdr[3]); stg(b);
                }
            }
        }
    }
    stg("done\n");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,StaticThread,nullptr,0,nullptr); }
    return TRUE;
}
