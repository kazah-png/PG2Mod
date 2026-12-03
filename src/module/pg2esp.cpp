// pg2esp.cpp - dump the player's NetworkObject Instance + NetworkedBehaviours.
// Confirmed: player meta (stride24 value@+16), snapshot@meta+0x20, header raw flags=0x20
// (no main TRSP), so the position lives in a behaviour (NetworkTransform._renderPosition
// @+0xB4). Try NetworkObjectMeta.Instance @+0xF0 -> NetworkObject -> NetworkedBehaviours
// @+0x70 (NetworkBehaviour[] -> elements at +0x20). Dump each behaviour's floats to find pos.
// Read-only, no runtime calls. MSVC: cl /O2 /MT /EHsc /LD pg2esp.cpp /Fe:pg2esp2.dll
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
static bool live(float f){ return f==f && f>-2e4f && f<2e4f; }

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
    sprintf_s(b,sizeof(b),"players live=%d count=%d\n",np,pCount); stg(b);

    uintptr_t ml=0; read8(sim+0x168,&ml,8);
    uintptr_t mArr=0; int32_t mCount=0;
    read8(ml+0x18,&mArr,8); read8(ml+0x20,&mCount,4);
    sprintf_s(b,sizeof(b),"metaLookup count=%d\n",mCount); stg(b);
    if(mCount>8192) mCount=8192;

    int reported=0;
    for(int i=0;i<mCount && reported<64;i++){
        int hash=0; intptr_t key=0; uintptr_t meta=0;
        uintptr_t e=mArr+0x20+(uintptr_t)i*24;
        read8(e,&hash,4);
        if(hash<0) continue;
        intptr_t nxt=0; read8(e+4,&nxt,4);
        if(nxt==-1) continue;
        read8(e+8,&key,8); read8(e+16,&meta,8);
        if(meta<0x10000||(meta&7)) continue;
        bool isP=false;
        for(int pi=0;pi<np;pi++){ if(playerIds[pi]==(int)key){ isP=true; break; } }
        if(!isP) continue;   // only players

        uintptr_t instance=0; read8(meta+0xF0,&instance,8);
        uintptr_t snap=0; read8(meta+0x20,&snap,8);
        uintptr_t rawp=0; if(snap>=0x10000) read8(snap+0x28,&rawp,8);
        sprintf_s(b,sizeof(b),"== PLAYER id=%lld meta=0x%llX instance=0x%llX snap=0x%llX raw=0x%llX ==\n",
            (long long)key,(unsigned long long)meta,(unsigned long long)instance,(unsigned long long)snap,(unsigned long long)rawp); stg(b);

        if(instance<0x10000){ stg("  no instance\n"); continue; }
        // dump instance header words
        uintptr_t nobj = instance;
        // NetworkObject fields: Ptr+0x20, _runner+0x30, Meta+0x38, NestedObjects+0x68, NetworkedBehaviours+0x70
        uintptr_t bArray=0; read8(nobj+0x70,&bArray,8);
        int bhCount=0;
        read8(bArray+0x18,&bhCount,4); // array length? (System.Array length at +0x18)
        unsigned char bld[0x20]={0};
        if(bArray>=0x10000) read8(bArray,&bld,0x20);
        uintptr_t bData = bArray? bArray+0x20 : 0;
        sprintf_s(b,sizeof(b),"  behaviours array=0x%llX len=%d data=0x%llX\n",(unsigned long long)bArray,bhCount,(unsigned long long)bData); stg(b);
        if(bData<0x10000) { stg("  no behaviour data\n"); continue; }
        if(bhCount>64) bhCount=64;
        // also scan instance for position floats broadly
        unsigned char idump[0x200]={0}; read8(nobj,idump,0x200);
        stg("  instance position-triple candidates: ");
        int pc=0;
        for(int o=0;o+12<0x200 && pc<6;o+=4){
            float f[3]; memcpy(f,idump+o,12);
            if(live(f[0])&&live(f[1])&&live(f[2])){
                float d2=f[0]*f[0]+f[1]*f[1]+f[2]*f[2];
                if(d2>1.0f && d2<1e8f){ char tmp[80]; sprintf_s(tmp,sizeof(tmp),"@%03X(%.1f,%.1f,%.1f) ",o,f[0],f[1],f[2]); stg(tmp); pc++; }
            }
        }
        stg("\n");
        // behaviours: each element is a pointer to NetworkBehaviour; scan each for floats
        for(int bi=0; bi<bhCount; bi++){
            uintptr_t bev=0; read8(bData+(uintptr_t)bi*8,&bev,8);
            if(bev<0x10000||(bev&7)) continue;
            unsigned char bd[0x240]={0}; read8(bev,bd,0x240);
            // NetworkTransform._renderPosition @+0xB4 ; also scan floats generally
            float rp[3]={0,0,0}; memcpy(rp,&((const unsigned char*)bd)[0xB4],12);
            bool rpok = live(rp[0])&&live(rp[1])&&live(rp[2]);
            // vtable ptr
            uintptr_t vt=0; memcpy(&vt,bd,8);
            sprintf_s(b,sizeof(b),"  behaviour[%d] vt=0x%llX rp@B4=(%.1f,%.1f,%.1f)%s\n",
                bi,(unsigned long long)vt,rp[0],rp[1],rp[2],rpok?" <POS?":"");
            // for safety append any plausible world triple found in the behaviour
            int added=0;
            for(int o=0;o+12<0x240 && added<4;o+=4){
                float f[3]; memcpy(f,bd+o,12);
                if(live(f[0])&&live(f[1])&&live(f[2])){
                    float d2=f[0]*f[0]+f[1]*f[1]+f[2]*f[2];
                    if(d2>1.0f && d2<1e8f && f[1]>-100&&f[1]<300){ char tmp[128]; sprintf_s(tmp,sizeof(tmp),"   f@%03X=(%.1f,%.1f,%.1f)\n",o,f[0],f[1],f[2]); stg(tmp); added++; }
                }
            }
        }
        stg("\n");
        reported++;
    }
    sprintf_s(b,sizeof(b),"done reported=%d\n",reported); stg(b);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EspThread,nullptr,0,nullptr); }
    return TRUE;
}
