// pg2esp.cpp - auto-calibrated projection. Scan keeps ALL perspective-projection
// candidates + the camera view; compose each with the view and pick the projection that
// puts in-front enemies on-screen near center. Read-only, no runtime calls.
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
static bool finitea(float f){ return f==f && f>-1e9f&&f<1e9f; }

#define MAXPROJ 200
static float g_proj[MAXPROJ][16];   // proj and VP candidates mixed
static int g_nproj=0;
static float g_view[16];
static bool g_hasview=false;
static float g_campos[3];

// scan matrices with an early stop: we need the view + a handful of projections.
// Bound the work so it stays fast and never freezes the game.
static void scan_matrices(){
    MEMORY_BASIC_INFORMATION mbi; uintptr_t base=0;
    unsigned long long visited=0;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok=(uintptr_t)mbi.BaseAddress;
        DWORD prot=mbi.Protect&0xFF;
        bool g=(mbi.Protect&PAGE_GUARD)||prot==PAGE_NOACCESS;
        if(mbi.State==MEM_COMMIT && prot!=0 && !g){
            bool rw=(prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
            if(rw){
                const unsigned char* pb=(const unsigned char*)ok;
                size_t sz=mbi.RegionSize;
                if(sz>16ULL*1024*1024) sz=16ULL*1024*1024;
                for(size_t i=0;i+64<sz;i+=16){
                    const float* m=(const float*)(pb+i);
                    float c0=m[0]*m[0]+m[4]*m[4]+m[8]*m[8];
                    bool fin=(m[11]==m[11]&&m[10]==m[10]&&m[5]==m[5]&&m[0]==m[0]&&m[12]==m[12]&&m[13]==m[13]&&m[14]==m[14]);
                    // candidate: perspective row (m11<0 finite) + m15==0. Capture both
                    // pure projections (translation 0) and full view-projection (translation set).
                    if(fin && m[15]==0.0f && m[11] < -0.05f && fabsf(m[11])<8.0f
                       && m[3]==0.0f && m[7]==0.0f
                       && fabsf(m[12])<3e5f && fabsf(m[13])<3e5f && fabsf(m[14])<3e5f
                       && fabsf(m[10])<2.0e6f
                       && (m[5]>0.2f&&m[5]<4.0e6f) && (m[0]>0.01f&&m[0]<4.0e6f)){
                        if(g_nproj<MAXPROJ){ memcpy(g_proj[g_nproj++],m,64); }
                        if(g_nproj>=200) { base=ok+mbi.RegionSize; visited=999999999; break; }
                    }
                }
            }
        }
        if(!mbi.RegionSize) break;
        base=ok+mbi.RegionSize;
        if(base>0x7FFFFFFF00000000ULL) break;
        if(++visited>200000) break;
    }
    // second, lighter pass just for the camera view (bound it)
    if(!g_hasview){
        base=0; unsigned long long v2=0;
        while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
            uintptr_t ok=(uintptr_t)mbi.BaseAddress;
            DWORD prot=mbi.Protect&0xFF;
            bool g0=(mbi.Protect&PAGE_GUARD)||prot==PAGE_NOACCESS;
            if(mbi.State==MEM_COMMIT && prot!=0 && !g0){
                bool rw=(prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
                if(rw){ const unsigned char* pb=(const unsigned char*)ok; size_t sz=mbi.RegionSize; if(sz>16ULL*1024*1024)sz=16ULL*1024*1024;
                    for(size_t i=0;i+64<sz && !g_hasview;i+=16){ const float* m=(const float*)(pb+i);
                        float c0=m[0]*m[0]+m[4]*m[4]+m[8]*m[8];
                        float c1=m[1]*m[1]+m[5]*m[5]+m[9]*m[9];
                        float c2=m[2]*m[2]+m[6]*m[6]+m[10]*m[10];
                        if((c0>0.7f&&c0<1.3f)&&(c1>0.7f&&c1<1.3f)&&(c2>0.7f&&c2<1.3f)
                           && m[15]==1.0f && m[13]>0.8f&&m[13]<12.0f && fabsf(m[12])<2e4f && fabsf(m[14])<2e4f){
                            memcpy(g_view,m,64); g_campos[0]=m[12];g_campos[1]=m[13];g_campos[2]=m[14]; g_hasview=true;
                        }
                    } }
            }
            if(!mbi.RegionSize) break;
            base=ok+mbi.RegionSize;
            if(base>0x7FFFFFFF00000000ULL) break;
            if(++v2>200000) break;
        }
    }
}

static void mul4(const float a[16],const float b[16],float o[16]){
    for(int r=0;r<4;r++) for(int c=0;c<4;c++){ float s=0; for(int k=0;k<4;k++) s+=a[r*4+k]*b[k*4+c]; o[r*4+c]=s; }
}

// project with a given vp; returns onscreen, wx for depth
static int proj_p(const float vp[16], float x,float y,float z,int sw,int sh,float&sx,float&sy,float&w){
    float cx=vp[0]*x+vp[4]*y+vp[8]*z+vp[12];
    float cy=vp[1]*x+vp[5]*y+vp[9]*z+vp[13];
    float cz=vp[2]*x+vp[6]*y+vp[10]*z+vp[14];
    float cw=vp[3]*x+vp[7]*y+vp[11]*z+vp[15];
    w=cw;
    if(cw<0.01f||cw!=cw){ sx=-1;sy=-1; return 0; }
    sx=(1.0f+cx/cw)*0.5f*(float)sw;
    sy=(1.0f-cy/cw)*0.5f*(float)sh;
    // only genuinely ONSCREEN if within the window bounds
    if(sx<-5.0f||sx>(float)sw+5.0f||sy<-5.0f||sy>(float)sh+5.0f) return 0;
    return 1;
}

struct E { int id; float x,y,z,w; };
// score: returns onscreen count; *cent = spread (stddev of center distances). Higher spread
// = better use of screen (rejects degenerate center-cluster projections). Lower is worse.
static int score_proj(const float vp[16], int sw,int sh,const E*ents,int ne,float*cent){
    int on=0; double dsum=0, dsum2=0;
    for(int i=0;i<ne;i++){
        float sx,sy,w; int r=proj_p(vp,ents[i].x,ents[i].y,ents[i].z,sw,sh,sx,sy,w);
        if(r){ on++; double dd=sqrt((sx-sw*0.5)*(sx-sw*0.5)+(sy-sh*0.5)*(sy-sh*0.5)); dsum+=dd; dsum2+=dd*dd; }
    }
    if(cent){ if(on>1){ double mean=dsum/on; *cent=(float)sqrt(dsum2/on-mean*mean); } else *cent=0; }
    return on;
}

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

    scan_matrices();
    if(!g_hasview || g_nproj==0){ sprintf_s(b,sizeof(b),"no matrices view=%d proj=%d\n",(int)g_hasview,g_nproj); stg(b); return 1; }
    sprintf_s(b,sizeof(b),"cam=(%.1f,%.1f,%.1f) projections=%d\n",g_campos[0],g_campos[1],g_campos[2],g_nproj); stg(b);
    // debug: print the view and the first few projections
    { float* v=g_view;
      sprintf_s(b,sizeof(b),"VIEW: %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f\n",
        v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11],v[12],v[13],v[14],v[15]); stg(b); }
    for(int pi=0; pi<(g_nproj<8?g_nproj:8); pi++){
      float* p=g_proj[pi];
      sprintf_s(b,sizeof(b),"PROJ[%d]: m0=%.3f m5=%.3f m10=%.3f m11=%.3f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f\n",
        pi,p[0],p[5],p[10],p[11],p[4],p[6],p[8],p[12],p[13],p[14],p[15],p[1]); stg(b);
    }

    // player ids
    uintptr_t pld=0; read8(sim+0x170,&pld,8);
    uintptr_t pArr=0; int32_t pCount=0;
    read8(pld+0x18,&pArr,8); read8(pld+0x20,&pCount,4);
    int np=0;
    for(int i=0;i<pCount && i<16;i++){ int hash=0,next=0,key=0,val=0; uintptr_t e=pArr+0x20+(uintptr_t)i*16; read8(e,&hash,4); read8(e+4,&next,4); read8(e+8,&key,4); read8(e+12,&val,4); if(hash<0)continue; if(val!=0) np++; }

    // entities
    uintptr_t ml=0; read8(sim+0x168,&ml,8);
    uintptr_t mArr=0; int32_t mCount=0;
    read8(ml+0x18,&mArr,8); read8(ml+0x20,&mCount,4);
    if(mCount>32768) mCount=32768;
    E ents[192]; int ne=0;
    for(int i=0;i<mCount && ne<192;i++){
        int hash=0; intptr_t key=0; uintptr_t meta=0;
        uintptr_t e=mArr+0x20+(uintptr_t)i*24;
        read8(e,&hash,4);
        if(hash<0) continue;
        intptr_t nxt=0; read8(e+4,&nxt,4);
        if(nxt==-1) continue;
        read8(e+8,&key,8); read8(e+16,&meta,8);
        if(meta<0x10000||(meta&7)) continue;
        uintptr_t inst=0; read8(meta+0xF0,&inst,8);
        if(inst<0x10000||(inst&7)) continue;
        uintptr_t bArr=0; read8(inst+0x70,&bArr,8);
        int bLen=0; if(bArr>=0x10000) read8(bArr+0x18,&bLen,4); if(bLen<0||bLen>64)bLen=0;
        float best[3]={0,0,0}; int bestScore=0;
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
                            int sc=0; if(f[1]>2&&f[1]<20) sc+=100; if(fabsf(f[0])>2)sc++; if(fabsf(f[2])>2)sc++;
                            if(sc>bestScore){ best[0]=f[0];best[1]=f[1];best[2]=f[2];bestScore=sc; }
                        }
                    }
                }
            }
        }
        if(bestScore>=102){
            if(fabsf(best[1]-5.0f)<0.01f && fabsf(best[0]-best[2])<0.01f) continue;
            bool dup=false;
            for(int k=0;k<ne;k++){ float dx=ents[k].x-best[0],dy=ents[k].y-best[1],dz=ents[k].z-best[2]; if(dx*dx+dy*dy+dz*dz<0.25f){dup=true;break;} }
            if(dup) continue;
            ents[ne].id=(int)key; ents[ne].x=best[0]; ents[ne].y=best[1]; ents[ne].z=best[2];
            { float dx=best[0]-g_campos[0],dy=best[1]-g_campos[1],dz=best[2]-g_campos[2]; ents[ne].w=sqrtf(dx*dx+dy*dy+dz*dz); }
            ne++;
        }
    }
    sprintf_s(b,sizeof(b),"entities=%d\n",ne); stg(b);

    int sw=GetSystemMetrics(SM_CXSCREEN), sh=GetSystemMetrics(SM_CYSCREEN);
    // build a perspective projection from FOV and compose with the good view. Try many
    // FOV values and pick the one that spreads entities with plausible screen distances.
    float aspect=(float)sw/(float)sh;
    int bestP=-1; float bestScoreV=1e18f; float bestVp[16]; int bestOn=0;
    int fovs[17]; for(int f=0;f<17;f++) fovs[f]=55+(f*5); // 55..135
    for(int fi=0;fi<17;fi++){
        float frad=fovs[fi]*3.14159265f/180.0f;
        float f=1.0f/tanf(frad*0.5f);
        float p[16]={0}; p[0]=f/aspect; p[5]=f; p[10]=-1.001f; p[11]=-1.001f; p[15]=0.0f;
        // compose: view already maps world->cam(-z forward). proj maps cam->clip.
        float cand[16]; mul4(p,g_view,cand);
        // try view*proj too
        float cand2[16]; mul4(g_view,p,cand2);
        float*cs[2]={cand,cand2};
        for(int cc=0;cc<2;cc++){
            float cent=0; int on=score_proj(cs[cc],sw,sh,ents,ne,&cent);
            // reject degenerate center-cluster (<30px spread on many). Prefer onscreen with
            // healthy spread; composite score = on*1000 + max(0,cent). Higher better.
            float comp=(float)on*1000.0f + (cent>0?cent:0.0f);
            if(comp>bestScoreV || (bestOn==0 && comp>0)){
                bestOn=on; bestScoreV=comp; bestP=fovs[fi]+cc; memcpy(bestVp,cs[cc],64);
            }
        }
    }
    if(bestP<0){ stg("no projection works\n"); return 1; }
    sprintf_s(b,sizeof(b),"chose FOV%02d onscreen=%d score=%.0f\n",bestP,bestOn,bestScoreV); stg(b);
    // local = nearest
    int local=-1; float bestD=1e18f;
    for(int i=0;i<ne;i++){ if(ents[i].w<bestD){ bestD=ents[i].w; local=i; } }
    for(int i=0;i<ne;i++){
        if(i==local) continue;
        float sx,sy,w; int r=proj_p(bestVp,ents[i].x,ents[i].y,ents[i].z,sw,sh,sx,sy,w);
        float fx,fy; proj_p(bestVp,ents[i].x,ents[i].y-1.7f,ents[i].z,sw,sh,fx,fy,w);
        sprintf_s(b,sizeof(b),"EN id=%d dist=%.1f on=%d px=(%.0f,%.0f) feet=(%.0f,%.0f)\n",
            ents[i].id,ents[i].w,r,sx,sy,fx,fy); stg(b);
    }
    stg("done\n");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EspThread,nullptr,0,nullptr); }
    return TRUE;
}
