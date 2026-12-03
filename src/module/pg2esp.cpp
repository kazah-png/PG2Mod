// pg2esp.cpp - FULLY-EXTERNAL enemy position reader.
// Walks the Fusion Simulation live:
//   runner._simulation(+0x58) -> Simulation
//   Simulation._playerDataLookup(+0x170) = Dictionary<PlayerRef, NetworkId>
//   Simulation._metaLookup(+0x168)       = Dictionary<NetworkId, NetworkObjectMeta>
//   NetworkObjectMeta._renderOrReceived(+0x28) = NetworkObjectHeaderSnapshot
//     snapshot._ptr(+0x28) -> raw int* ; raw[0]=Id, raw[6]=Flags (HasMainNetworkTRSP=8)
//   TRSP position = raw[20+2..20+4] (x,y,z) floats (main TRSP right after 20-word header)
// Read-only, no game writes, no runtime calls. Does not crash (same backbone as pg2static).
// MSVC: cl /O2 /MT /EHsc /LD pg2esp.cpp /Fe:pg2esp.dll /link user32.lib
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
    if(read8(obj+0x18,&sz,4) && read8(obj+0x10,&its,8)){
        return sz>=0 && sz<65536 && its>0x10000 && !(its&0x7);
    }
    return false;
}
static bool like_dict(uintptr_t obj){
    if(!obj||obj<0x10000) return false;
    int32_t cnt=0; uintptr_t bk=0, en=0;
    if(read8(obj+0x20,&cnt,4) && read8(obj+0x10,&bk,8) && read8(obj+0x18,&en,8)){
        return cnt>=0&&cnt<65536 && bk>0x10000&&en>0x10000 && !(bk&7)&&!(en&7);
    }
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
        if(Q<0x10000 || (Q&7)) continue;
        uintptr_t v=0;
        if(read8(Q+0x20,&v,8)){ if(like_list(v)){ sf=Q; instVal=v; break; } }
    }
    if(!sf){ stg("static_fields not located\n"); return 1; }

    int32_t sz=0; uintptr_t items=0;
    read8(instVal+0x18,&sz,4); read8(instVal+0x10,&items,8);
    uintptr_t runner=0;
    if(sz>0) read8(items+0x20,&runner,8);
    if(!runner){ stg("no runner\n"); return 1; }

    uintptr_t sim=0; read8(runner+0x58,&sim,8);
    if(!sim){ stg("no simulation\n"); return 1; }
    char b[256];

    // dictionary of players
    uintptr_t pld=0; read8(sim+0x170,&pld,8);
    // dictionary networkid->meta
    uintptr_t ml=0;   read8(sim+0x168,&ml,8);
    sprintf_s(b,sizeof(b),"playerDataLookup=0x%llX metaLookup=0x%llX\n",(unsigned long long)pld,(unsigned long long)ml); stg(b);
    if(!like_dict(pld)){ stg("playerDataLookup not dict-like\n"); return 1; }

    uintptr_t pArr=0; int32_t pCount=0;
    read8(pld+0x18,&pArr,8); read8(pld+0x20,&pCount,4);
    sprintf_s(b,sizeof(b),"players count=%d arr=0x%llX\n",pCount,(unsigned long long)pArr); stg(b);
    // array data starts at +0x20 ; entry{hash,next,key,val} size16
    uintptr_t pEntries=pArr+0x20;
    int playerIds[64]; int np=0;
    for(int i=0;i<64;i++){
        int hash=0,next=0,key=0,val=0;
        uintptr_t e=pEntries+ (uintptr_t)i*16;
        read8(e,&hash,4); read8(e+4,&next,4); read8(e+8,&key,4); read8(e+12,&val,4);
        if(hash<0) continue;               // free/tombstone slot (hash==-1)
        if(next==-1) playerIds[np++]=val;  // live entry
        if(np>64) break;
        sprintf_s(b,sizeof(b),"  player[%d] ref=%d networkId=%d\n",np-1,key,val); stg(b);
    }

    // resolver: iterate _metaLookup, find metas whose header Id matches a player networkId,
    // and read TRSP position from the raw header.
    if(!like_dict(ml)){ stg("metaLookup not dict-like\n"); return 1; }
    uintptr_t mArr=0; int32_t mCount=0;
    read8(ml+0x18,&mArr,8); read8(ml+0x20,&mCount,4);
    sprintf_s(b,sizeof(b),"metaLookup count=%d arr=0x%llX\n",mCount,(unsigned long long)mArr); stg(b);
    uintptr_t mEntries=mArr+0x20;
    if(mCount>131072) mCount=131072;

    int found=0;
    for(int i=0;i<mCount;i++){
        int hash=0; intptr_t key=0; uintptr_t meta=0;
        uintptr_t e=mEntries+(uintptr_t)i*24;   // Entry{hash(4),next(4),key(8),value(8)}=24
        read8(e,&hash,4);
        if(hash<0) continue;
        intptr_t nxt=0; read8(e+4,&nxt,4);
        if(nxt==-1) continue;                    // not live
        read8(e+8,&key,8); read8(e+16,&meta,8);  // key=NetworkId(8), value=pointer(8)
        if(meta<0x10000 || (meta&7)) continue;
        // meta._renderOrReceived +0x28 -> snapshot obj, snapshot._ptr +0x28 -> raw
        uintptr_t snap=0; read8(meta+0x28,&snap,8);
        if(snap<0x10000) continue;
        uintptr_t rawp=0; read8(snap+0x28,&rawp,8);
        if(rawp<0x10000) continue;
        int id=0; read8(rawp,&id,4);
        int flags=0; read8(rawp+24,&flags,4);
        bool isPlayer=false;
        for(int pi=0; pi<np; pi++){
            if(playerIds[pi]!=0 && id==playerIds[pi]){ isPlayer=true; break; }
        }
        // TRSP: only if HasMainNetworkTRSP flag(8)
        float x=0,y=0,z=0;
        if(flags & 8){
            memcpy(&x, (const unsigned char*)rawp+88, 4);
            memcpy(&y, (const unsigned char*)rawp+92, 4);
            memcpy(&z, (const unsigned char*)rawp+96, 4);
        }
        int stateAuth=0; read8(rawp+32,&stateAuth,4);
        sprintf_s(b,sizeof(b),"  OBJ id=%d key=%lld %s flags=%02X trsp=%d pos=(%.1f,%.1f,%.1f) stateAuth=%d\n",
            id,(long long)key,isPlayer?"<PLAYER>":"",flags,(flags&8)?1:0,x,y,z,stateAuth); stg(b);
        if(++found>200) break;
    }
    sprintf_s(b,sizeof(b),"done found=%d\n",found); stg(b);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EspThread,nullptr,0,nullptr); }
    return TRUE;
}
