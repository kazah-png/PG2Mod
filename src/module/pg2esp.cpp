// pg2esp.cpp - find avatar NetworkObjects via meta.Instance, read NetworkTransform
// render position from behaviours. Player-refs are logical structs; avatars are real
// NetworkObjects with Instance+0xF0 -> NetworkedBehaviours(+0x70) -> behaviours ->
// position. Read-only, no runtime calls. MSVC: cl /O2 /MT /EHsc /LD pg2esp.cpp
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <math.h>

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
static bool live(float f){ return f==f && f>-2e5f && f<2e5f; }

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
    char b[320];

    uintptr_t pld=0; read8(sim+0x170,&pld,8);
    uintptr_t pArr=0; int32_t pCount=0;
    read8(pld+0x18,&pArr,8); read8(pld+0x20,&pCount,4);
    int playerIds[16]={0}; int np=0;
    for(int i=0;i<pCount && i<16;i++){
        int hash=0,next=0,key=0,val=0;
        uintptr_t e=pArr+0x20+(uintptr_t)i*16;
        read8(e,&hash,4); read8(e+4,&next,4); read8(e+8,&key,4); read8(e+12,&val,4);
        if(hash<0) continue;
        if(val!=0){ playerIds[np++]=val; sprintf_s(b,sizeof(b),"player[%d] ref=%d id=%d\n",np-1,key,val); stg(b); }
    }
    sprintf_s(b,sizeof(b),"players=%d\n",np); stg(b);

    uintptr_t ml=0; read8(sim+0x168,&ml,8);
    uintptr_t mArr=0; int32_t mCount=0;
    read8(ml+0x18,&mArr,8); read8(ml+0x20,&mCount,4);
    sprintf_s(b,sizeof(b),"metaLookup count=%d\n",mCount); stg(b);
    if(mCount>32768) mCount=32768;

    int hits=0, instCount=0;
    for(int i=0;i<mCount;i++){
        int hash=0; intptr_t key=0; uintptr_t meta=0;
        uintptr_t e=mArr+0x20+(uintptr_t)i*24;
        read8(e,&hash,4);
        if(hash<0) continue;
        intptr_t nxt=0; read8(e+4,&nxt,4);
        if(nxt==-1) continue;
        read8(e+8,&key,8); read8(e+16,&meta,8);
        if(meta<0x10000||(meta&7)) continue;
        bool isPk=false; for(int pi=0;pi<np;pi++) if(playerIds[pi]==(int)key) isPk=true;
        // Instance
        uintptr_t inst=0; read8(meta+0xF0,&inst,8);
        if(inst<0x10000||(inst&7)) continue;
        instCount++;
        // NetworkObject.NetworkedBehaviours @+0x70 (array)
        uintptr_t bArr=0; read8(inst+0x70,&bArr,8);
        int bLen=0; if(bArr>=0x10000) read8(bArr+0x18,&bLen,4); // array Length at +0x18
        if(bLen>64) bLen=64;
        if(bArr<0x10000) bLen=0;
        // scan instance bytes + behave for position
        unsigned char idu[0x180]={0}; read8(inst,idu,0x180);
        int bestOff=-1; float bestY=999;
        for(int o=0;o+12<0x180;o+=4){
            float f[3]; memcpy(f,idu+o,12);
            if(live(f[0])&&live(f[1])&&live(f[2])){
                if(f[1]>0&&f[1]<400&&fabsf(f[0])<20000&&fabsf(f[2])<20000){
                    float d2=f[0]*f[0]+f[1]*f[1]+f[2]*f[2];
                    if(d2>1&&d2<1e8f){ if(fabsf(f[1]-8)<fabsf(bestY-8)){bestY=f[1];bestOff=o;} }
                }
            }
        }
        if(bestOff<0 && bLen>0 && bArr>=0x10000){
            for(int bi=0;bi<bLen&&bestOff<0;bi++){
                uintptr_t bev=0; read8(bArr+0x20+(uintptr_t)bi*8,&bev,8);
                if(bev<0x10000) continue;
                unsigned char bd[0x240]={0}; read8(bev,bd,0x240);
                for(int o=0;o+12<0x240;o+=4){
                    float f[3]; memcpy(f,bd+o,12);
                    if(live(f[0])&&live(f[1])&&live(f[2])&&f[1]>0&&f[1]<400){
                        if(fabsf(f[0])<20000&&fabsf(f[2])<20000){
                            float d2=f[0]*f[0]+f[1]*f[1]+f[2]*f[2];
                            if(d2>1&&d2<1e8f&&fabsf(f[1]-8)<fabsf(bestY-8)){bestY=f[1];}
                        }
                    }
                }
            }
        }
        float px=0,py=0,pz=0;
        if(bestOff>=0){
            unsigned char bb[0x240]={0}; read8(inst,bb,0x240);
            memcpy(&px,bb+bestOff,4); memcpy(&py,bb+bestOff+4,4); memcpy(&pz,bb+bestOff+8,4);
        }
        sprintf_s(b,sizeof(b),"AV i=%d inst=0x%llX %s pos=(%.2f,%.2f,%.2f)\n",
            (int)key,(unsigned long long)inst,(isPk?"<PLAYERREF>":""),px,py,pz); stg(b);
        if(++hits>260) break;
    }
    sprintf_s(b,sizeof(b),"done inst=%d hits=%d\n",instCount,hits); stg(b);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EspThread,nullptr,0,nullptr); }
    return TRUE;
}
