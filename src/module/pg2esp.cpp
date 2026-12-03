// pg2esp.cpp - FULLY-EXTERNAL enemy position reader.
// stride confirmed: metaDict Entry{hash,next,key(NetworkId=int),value(ptr)}=24, value@+16.
//   NetworkObjectMeta._renderOrReceived(+0x28) = NetworkObjectHeaderSnapshot
//     snapshot._ptr(+0x28) -> raw ; header=20 words(80B) ; main TRSP right after:
//     NetworkTRSPData{Parent@0,Position@8(3 floats),...} => pos at raw+80+8 = raw+88
// Read-only, no runtime calls. Safe backbone (same as pg2static).
// MSVC: cl /O2 /MT /EHsc /LD pg2esp.cpp /Fe:pg2esp2.dll /link user32.lib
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

    // player ids
    uintptr_t pld=0; read8(sim+0x170,&pld,8);
    uintptr_t pArr=0; int32_t pCount=0;
    read8(pld+0x18,&pArr,8); read8(pld+0x20,&pCount,4);
    int playerIds[16]={0}; int np=0;
    for(int i=0;i<16;i++){
        int hash=0,next=0,key=0,val=0;
        uintptr_t e=pArr+0x20+(uintptr_t)i*16;
        read8(e,&hash,4); read8(e+4,&next,4); read8(e+8,&key,4); read8(e+12,&val,4);
        if(hash<0) continue;
        if(val!=0){ playerIds[np++]=val; sprintf_s(b,sizeof(b),"player[%d] ref=%d id=%d\n",np-1,key,val); stg(b); }
    }
    sprintf_s(b,sizeof(b),"players live=%d\n",np); stg(b);

    // metas: stride24, value@+16
    uintptr_t ml=0; read8(sim+0x168,&ml,8);
    uintptr_t mArr=0; int32_t mCount=0;
    read8(ml+0x18,&mArr,8); read8(ml+0x20,&mCount,4);
    sprintf_s(b,sizeof(b),"metaLookup count=%d arr=0x%llX\n",mCount,(unsigned long long)mArr); stg(b);
    if(mCount>8192) mCount=8192;

    int reported=0;
    for(int i=0;i<mCount && reported<200;i++){
        int hash=0; intptr_t key=0; uintptr_t meta=0;
        uintptr_t e=mArr+0x20+(uintptr_t)i*24;
        read8(e,&hash,4);
        if(hash<0) continue;
        intptr_t nxt=0; read8(e+4,&nxt,4);
        if(nxt==-1) continue;
        read8(e+8,&key,8); read8(e+16,&meta,8);
        if(meta<0x10000||(meta&7)) continue;
        // meta -> raw header
        uintptr_t snap=0; read8(meta+0x28,&snap,8);
        uintptr_t rawp=0;
        if(snap>=0x10000) read8(snap+0x28,&rawp,8);
        int id=0,flags=0,wc=0,bc=0;
        if(snap>=0x10000 && rawp>=0x10000){
            read8(rawp,&id,4); read8(rawp+4,&wc,2); read8(rawp+6,&bc,2); read8(rawp+24,&flags,4);
        }
        (void)id; (void)wc; (void)bc; (void)key; (void)hash; (void)nxt;
        bool isP=false;
        for(int pi=0;pi<np;pi++) if(playerIds[pi]!=(int)key){} else {isP=true;break;}
        if(!isP) continue;
        // read candidate position floats
        float p0[3]={0,0,0}, pA[3]={0,0,0}, pB[3]={0,0,0};
        if(rawp>=0x10000){
            memcpy(p0,&((const unsigned char*)rawp)[88],12);
            memcpy(pA,&((const unsigned char*)rawp)[0x80],12); // alt: raw+128
            memcpy(pB,&((const unsigned char*)rawp)[0x20],12); // alt: raw+32
        }
        bool saneA = flags&8;   // has main TRSP
        // prefer TRSP at +88 (post-header) ; fall back to +0x80 family if non-finite
        float*use=p0;
        if(!(live(use[0])&&live(use[1])&&live(use[2]))){ use=pA; if(!(live(use[0])&&live(use[1])&&live(use[2]))) use=pB; }
        sprintf_s(b,sizeof(b),"OBJ id=%d key=%lld <PLAYER> flags=%X snap=0x%llX raw=0x%llX\n  posA(88)=(%.2f,%.2f,%.2f) posB(128)=(%.2f,%.2f,%.2f) posC(32)=(%.2f,%.2f,%.2f) sane=%d\n",
            (int)key,(long long)key,flags,(unsigned long long)snap,(unsigned long long)rawp,
            p0[0],p0[1],p0[2],pA[0],pA[1],pA[2],pB[0],pB[1],pB[2],(int)saneA); stg(b);
        reported++;
    }
    sprintf_s(b,sizeof(b),"done reported=%d\n",reported); stg(b);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EspThread,nullptr,0,nullptr); }
    return TRUE;
}
