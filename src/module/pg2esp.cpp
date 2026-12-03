// pg2esp.cpp - scan ALL Instance objects' NetworkedBehaviours for a player-like
// position (y ~ 1..20). Players are logical (no inst); avatars are real objects with
// NetworkTransform in behaviours. Report every instance that yields a plausible pos.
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
static bool live(float f){ return f==f && f>-2e5f && f<2e5f; }

static DWORD WINAPI EspThread(LPVOID){
    clr();
    HMODULE ga=nullptr;
    for(int i=0;i<600 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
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
    char b[320];
    if(!dasms||!aimg||!icnt||!icls||!clsn||!iname){ stg("api missing\n"); return 1; }

    void* nr=nullptr; uintptr_t runner=0, sim=0;
    for(int attempt=0; attempt<360 && !sim; attempt++){
        size_t n=0; void* const* asms=(void* const*)dasms(nullptr,&n);
        void* fusion=nullptr;
        for(size_t a=0;a<n;a++){ void* img=aimg(asms[a]); const char* in=img?iname(img):""; if(in&&strstr(in,"Fusion.Runtime")){fusion=img;break;} }
        if(fusion && !nr){ size_t cn=icnt(fusion); if(cn>600000)cn=600000; for(size_t i=0;i<cn;i++){ void* c=icls(fusion,i); if(!c)continue; const char* nm=clsn(c); if(nm&&strcmp(nm,"NetworkRunner")==0){nr=c;break;} } }
        if(nr){
            uintptr_t sf=0, instVal=0;
            for(int ofs=0; ofs<0x300; ofs+=8){ uintptr_t Q=0; if(!read8((uintptr_t)nr+ofs,&Q,8))continue; if(Q<0x10000||(Q&7))continue; uintptr_t v=0; if(read8(Q+0x20,&v,8)){ if(like_list(v)){ sf=Q; instVal=v; break; } } }
            if(instVal){ int32_t sz=0; uintptr_t items=0; read8(instVal+0x18,&sz,4); read8(instVal+0x10,&items,8); uintptr_t r=0; if(sz>0)read8(items+0x20,&r,8); uintptr_t sm=0; if(r)read8(r+0x58,&sm,8); if(sm>=0x10000){ runner=r; sim=sm; } }
        }
        if(!sim) Sleep(250);
    }
    if(!sim){ stg("no runner\n"); return 1; }
    sprintf_s(b,sizeof(b),"runner=0x%llX sim=0x%llX\n",(unsigned long long)runner,(unsigned long long)sim); stg(b);

    // player ids (to tag)
    uintptr_t pld=0; read8(sim+0x170,&pld,8);
    uintptr_t pArr=0; int32_t pCount=0;
    read8(pld+0x18,&pArr,8); read8(pld+0x20,&pCount,4);
    int playerIds[16]={0}; int np=0;
    for(int i=0;i<pCount && i<16;i++){ int hash=0,next=0,key=0,val=0; uintptr_t e=pArr+0x20+(uintptr_t)i*16; read8(e,&hash,4); read8(e+4,&next,4); read8(e+8,&key,4); read8(e+12,&val,4); if(hash<0)continue; if(val!=0){ playerIds[np++]=val; } }
    sprintf_s(b,sizeof(b),"players=%d (%d %d %d)\n",np,playerIds[0],playerIds[1],playerIds[2]); stg(b);

    uintptr_t ml=0; read8(sim+0x168,&ml,8);
    uintptr_t mArr=0; int32_t mCount=0;
    read8(ml+0x18,&mArr,8); read8(ml+0x20,&mCount,4);
    sprintf_s(b,sizeof(b),"metaLookup count=%d\n",mCount); stg(b);
    if(mCount>32768) mCount=32768;

    int hits=0;
    for(int i=0;i<mCount;i++){
        int hash=0; intptr_t key=0; uintptr_t meta=0;
        uintptr_t e=mArr+0x20+(uintptr_t)i*24;
        read8(e,&hash,4);
        if(hash<0) continue;
        intptr_t nxt=0; read8(e+4,&nxt,4);
        if(nxt==-1) continue;
        read8(e+8,&key,8); read8(e+16,&meta,8);
        if(meta<0x10000||(meta&7)) continue;
        bool isPl=false; for(int pi=0;pi<np;pi++) if(playerIds[pi]==(int)key) isPl=true;
        uintptr_t inst=0; read8(meta+0xF0,&inst,8);
        if(inst<0x10000||(inst&7)) continue;
        uintptr_t bArr=0; read8(inst+0x70,&bArr,8);
        int bLen=0; if(bArr>=0x10000) read8(bArr+0x18,&bLen,4); if(bLen<0||bLen>64)bLen=0;
        // scan each behaviour for a plausible world pos
        float best[3]={0,0,0}; int bestScore=0;
        for(int bi=0; bi<bLen && bestScore>0 && false; bi++); // placeholder
        for(int bi=0; bi<bLen; bi++){
            uintptr_t bev=0; read8(bArr+0x20+(uintptr_t)bi*8,&bev,8);
            if(bev<0x10000||(bev&7)) continue;
            unsigned char bd[0x300]={0}; read8(bev,bd,0x300);
            for(int o=0x00;o+12<0x300;o+=4){
                float f[3]; memcpy(f,bd+o,12);
                if(live(f[0])&&live(f[1])&&live(f[2])){
                    if(f[1]>0.5f&&f[1]<60&&fabsf(f[0])<1e5f&&fabsf(f[2])<1e5f){
                        float d2=f[0]*f[0]+f[1]*f[1]+f[2]*f[2];
                        if(d2>2&&d2<1e6f){
                            // score: prefer y between 3 and 20 (character), larger magnitudes ok
                            int sc=0;
                            if(f[1]>2&&f[1]<20) sc+=100;
                            if(fabsf(f[0])>2) sc++; if(fabsf(f[2])>2) sc++;
                            if(sc>bestScore){ best[0]=f[0];best[1]=f[1];best[2]=f[2]; bestScore=sc; }
                        }
                    }
                }
            }
        }
        if(bestScore>0){
            char tag[16]="";
            if(isPl) strcpy_s(tag,sizeof(tag),"<PLAY>");
            sprintf_s(b,sizeof(b),"OBJ id=%d %s bLen=%d pos=(%.2f,%.2f,%.2f) score=%d\n",
                (int)key,tag,bLen,best[0],best[1],best[2],bestScore); stg(b);
            if(++hits>200) break;
        }
    }
    sprintf_s(b,sizeof(b),"done hits=%d\n",hits); stg(b);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EspThread,nullptr,0,nullptr); }
    return TRUE;
}
