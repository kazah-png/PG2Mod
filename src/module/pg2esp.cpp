// pg2esp.cpp - project enemy world positions to screen using the camera view-projection
// matrix. Outputs (screenX, screenY, onscreen, dist) so we can draw the ESP overlay.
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
static bool finitea(float f){ return f==f && f>-1e9f&&f<1e9f; }

// find the camera VIEW matrix (pose 3x3 + translation, m15==1) and the PROJECTION
// (perspective, m11==-1, m15==0). Compose clip = proj*view*world. Row-major m[i*4+j].
static bool find_vp(float out[3], float vp[16]){
    float view[16]={0}, proj[16]={0};
    MEMORY_BASIC_INFORMATION mbi; uintptr_t base=0;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok=(uintptr_t)mbi.BaseAddress;
        DWORD prot=mbi.Protect&0xFF;
        bool g=(mbi.Protect&PAGE_GUARD)||prot==PAGE_NOACCESS;
        if(mbi.State==MEM_COMMIT && prot!=0 && !g){
            bool rw=(prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
            if(rw){
                const unsigned char* pb=(const unsigned char*)ok;
                size_t sz=mbi.RegionSize;
                if(sz>64ULL*1024*1024) sz=64ULL*1024*1024;
                for(size_t i=0;i+64<sz;i+=16){
                    const float* m=(const float*)(pb+i);
                    float c0=m[0]*m[0]+m[4]*m[4]+m[8]*m[8];
                    float c1=m[1]*m[1]+m[5]*m[5]+m[9]*m[9];
                    float c2=m[2]*m[2]+m[6]*m[6]+m[10]*m[10];
                    // PURE projection: perspective, no translation
                    if(m[11] < -0.99f && m[15]==0.0f && m[12]==0.0f && m[13]==0.0f && m[14]==0.0f
                       && m[3]==0.0f && m[7]==0.0f && (m[5]>0.1f&&m[5]<10.0f) && (m[0]>0.1f&&m[0]<10.0f)){
                        memcpy(proj,m,64);
                    }
                    // VIEW: orthonormal pose, m15==1
                    if((c0>0.7f&&c0<1.3f)&&(c1>0.7f&&c1<1.3f)&&(c2>0.7f&&c2<1.3f)
                       && m[15]==1.0f && m[13]>0&&m[13]<25 && fabsf(m[12])<2e4f && fabsf(m[14])<2e4f){
                        memcpy(view,m,64); out[0]=m[12];out[1]=m[13];out[2]=m[14];
                    }
                }
            }
        }
        if(!mbi.RegionSize) break;
        base=ok+mbi.RegionSize;
        if(base>0x7FFFFFFF00000000ULL) break;
    }
    if(proj[11]>=-0.5f || view[15]!=1.0f) return false;
    for(int r=0;r<4;r++) for(int c=0;c<4;c++){ float s=0; for(int k=0;k<4;k++) s+=proj[r*4+k]*view[k*4+c]; vp[r*4+c]=s; }
    return true;
}

static void project(const float vp[16], float x,float y,float z, int sw,int sh, float&sx,float&sy,int&onscreen){
    // clip = vp * (x,y,z,1)
    float cx=vp[0]*x+vp[4]*y+vp[8]*z+vp[12];
    float cy=vp[1]*x+vp[5]*y+vp[9]*z+vp[13];
    float cz=vp[2]*x+vp[6]*y+vp[10]*z+vp[14];
    float cw=vp[3]*x+vp[7]*y+vp[11]*z+vp[15];
    onscreen=0;
    if(cw<0.01f||cw!=cw){ sx=-1;sy=-1; return; }
    float nx=cx/cw, ny=cy/cw;
    // NDC -> screen (DirectX style)
    sx=(1.0f+nx)*0.5f*(float)sw;
    sy=(1.0f-ny)*0.5f*(float)sh;
    if(sx<0||sx>sw||sy<0||sy>sh) return;
    onscreen=1;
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

    float cam[3]={0,0,0}, vp[16];
    bool hc=find_vp(cam, vp);
    sprintf_s(b,sizeof(b),"cam=%s (%.2f,%.2f,%.2f)\n",hc?"yes":"no",cam[0],cam[1],cam[2]); stg(b);
    int sw=GetSystemMetrics(SM_CXSCREEN), sh=GetSystemMetrics(SM_CYSCREEN);
    sprintf_s(b,sizeof(b),"screen %dx%d\n",sw,sh); stg(b);
    if(!hc){ stg("no cam\n"); return 1; }
    // print the projection for sanity
    sprintf_s(b,sizeof(b),"vp: %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f\n",
        vp[0],vp[1],vp[2],vp[3],vp[4],vp[5],vp[6],vp[7],vp[8],vp[9],vp[10],vp[11],vp[12],vp[13],vp[14],vp[15]); stg(b);

    uintptr_t ml=0; read8(sim+0x168,&ml,8);
    uintptr_t mArr=0; int32_t mCount=0;
    read8(ml+0x18,&mArr,8); read8(ml+0x20,&mCount,4);
    sprintf_s(b,sizeof(b),"metaLookup count=%d\n",mCount); stg(b);
    if(mCount>32768) mCount=32768;

    struct E { int id; float x,y,z,w; };
    E ents[256]; int ne=0;
    for(int i=0;i<mCount && ne<256;i++){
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
            { float dx=best[0]-cam[0],dy=best[1]-cam[1],dz=best[2]-cam[2]; ents[ne].w=sqrtf(dx*dx+dy*dy+dz*dz); }
            ne++;
        }
    }
    sprintf_s(b,sizeof(b),"entities=%d\n",ne); stg(b);
    // local = min dist
    int local=-1; float bestD=1e18f;
    for(int i=0;i<ne;i++){ if(ents[i].w<bestD){ bestD=ents[i].w; local=i; } }
    for(int i=0;i<ne;i++){
        if(i==local) continue; // skip self
        float sx,sy; int on;
        project(vp,ents[i].x,ents[i].y,ents[i].z,sw,sh,sx,sy,on);
        // also project feet (y-1.7)
        float fx,fy; int fon;
        project(vp,ents[i].x,ents[i].y-1.7f,ents[i].z,sw,sh,fx,fy,fon);
        sprintf_s(b,sizeof(b),"EN id=%d dist=%.1f world=(%.1f,%.1f,%.1f) -> on=%d px=(%.0f,%.0f) feet=(%.0f,%.0f)\n",
            ents[i].id,ents[i].w,ents[i].x,ents[i].y,ents[i].z,on,sx,sy,fx,fy); stg(b);
    }
    stg("done\n");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EspThread,nullptr,0,nullptr); }
    return TRUE;
}
