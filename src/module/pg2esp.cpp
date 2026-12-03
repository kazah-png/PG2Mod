// pg2esp.cpp - FULLY-EXTERNAL enemy position reader (DIAGNOSTIC pass).
// Walks the Fusion Simulation live:
//   runner._simulation(+0x58) -> Simulation
//   Simulation._playerDataLookup(+0x170) = Dictionary<PlayerRef, NetworkId>
//   Simulation._metaLookup(+0x168)       = Dictionary<NetworkId, NetworkObjectMeta>
// Read-only, no game writes. No runtime calls (safe backbone, same as pg2static).
// This build DUMPS the metaDict raw entries to find the right key/value offsets.
// MSVC: cl /O2 /MT /EHsc /LD pg2esp.cpp /Fe:pg2esp.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static const char* LOG="C:\\pg2\\esp_log.txt";
static void stg(const char* s){
    HANDLE hf=CreateFileA(LOG,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}
static void clr(){ HANDLE hf=CreateFileA(LOG,GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0); if(hf!=INVALID_HANDLE_VALUE) CloseHandle(hf); }
static bool read8(uintptr_t a, void* out, size_t n){
    SIZE_T r=0; return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)a,out,n,&r)&&r==n;
}
static bool like_list(uintptr_t obj){
    if(!obj||obj<0x10000) return false;
    int32_t sz=0; uintptr_t its=0, vt=0;
    if(!read8(obj,&vt,8)) return false;
    if(read8(obj+0x18,&sz,4) && read8(obj+0x10,&its,8)) return sz>=0&&sz<65536&&its>0x10000&&!(its&7);
    return false;
}

static DWORD WINAPI EspThread(LPVOID){
    clr();
    HMODULE ga=nullptr;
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

    uintptr_t sf=0, instVal=0;
    for(int ofs=0; ofs<0x300; ofs+=8){
        uintptr_t Q=0;
        if(!read8((uintptr_t)nr+ofs,&Q,8)) continue;
        if(Q<0x10000||(Q&7)) continue;
        uintptr_t v=0;
        if(read8(Q+0x20,&v,8)){ if(like_list(v)){ sf=Q; instVal=v; break; } }
    }
    if(!sf){ stg("static_fields not located\n"); return 1; }
    int32_t sz=0; uintptr_t items=0;
    read8(instVal+0x18,&sz,4); read8(instVal+0x10,&items,8);
    uintptr_t runner=0; if(sz>0) read8(items+0x20,&runner,8);
    if(!runner){ stg("no runner\n"); return 1; }
    uintptr_t sim=0; read8(runner+0x58,&sim,8);
    if(!sim){ stg("no simulation\n"); return 1; }
    char b[300];

    // ---- player ids (works) ----
    uintptr_t pld=0; read8(sim+0x170,&pld,8);
    uintptr_t pArr=0; int32_t pCount=0;
    read8(pld+0x18,&pArr,8); read8(pld+0x20,&pCount,4);
    int playerIds[16]={0}; int np=0;
    for(int i=0;i<16;i++){
        int hash=0,next=0,key=0,val=0;
        uintptr_t e=pArr+0x20+(uintptr_t)i*16;
        read8(e,&hash,4); read8(e+4,&next,4); read8(e+8,&key,4); read8(e+12,&val,4);
        if(hash<0) continue;
        if(next>=-1 && val!=0){ playerIds[np++]=val; sprintf_s(b,sizeof(b),"player[%d] ref=%d id=%d\n",np-1,key,val); stg(b); }
    }
    sprintf_s(b,sizeof(b),"players live=%d\n",np); stg(b);

    // ---- meta dict: dump raw entries ----
    uintptr_t ml=0; read8(sim+0x168,&ml,8);
    uintptr_t mArr=0; int32_t mCount=0;
    read8(ml+0x18,&mArr,8); read8(ml+0x20,&mCount,4);
    sprintf_s(b,sizeof(b),"metaLookup count=%d arr=0x%llX\n",mCount,(unsigned long long)mArr); stg(b);
    if(mCount>4096) mCount=4096;

    // First: find the slot whose key (as int at +8) == a player id. Try entry stride 16/24/32.
    int strides[3]={16,24,32};
    for(int s=0;s<3;s++){ int stride=strides[s];
        int hits=0;
        for(int i=0;i<mCount && hits<8;i++){
            int hash=0,next=0; intptr_t k8=0; uintptr_t v16=0,v24=0;
            uintptr_t e=mArr+0x20+(uintptr_t)i*stride;
            read8(e,&hash,4); read8(e+4,&next,4);
            if(hash<0) continue;
            read8(e+8,&k8,8);
            read8(e+16,&v16,8);
            if(stride>=24) read8(e+24,&v24,8);
            int kid=(int)k8;
            bool isP=false; for(int pi=0;pi<np;pi++) if(playerIds[pi]==kid) isP=true;
            if(isP){
                sprintf_s(b,sizeof(b),"  stride%02d [%d] h=%d n=%d key=0x%llX(int %d)  v@16=0x%llX v@24=0x%llX\n",
                    stride,i,hash,next,(unsigned long long)k8,kid,(unsigned long long)v16,(unsigned long long)v24); stg(b);
                hits++;
            }
        }
        sprintf_s(b,sizeof(b),"  stride%02d player-key hits=%d\n",stride,hits); stg(b);
    }
    stg("done\n");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EspThread,nullptr,0,nullptr); }
    return TRUE;
}
