// pg2esp_ovl.cpp - ESP overlay for Pixel Gun 2 (per-pixel alpha layered window).
// Injected once; creates its own always-on-top layered GDI window that does NOT touch the
// game's D3D. Each frame: read camera view + avatar positions from the Fusion sim,
// project world->screen with calibrated view+FOV, draw ESP boxes + distance. The overlay
// is a separate HWND with per-pixel alpha (UpdateLayeredWindow), the standard reliable
// technique. END or ESC exits. MSVC: cl /O2 /MT /EHsc /LD ... /link user32.lib gdi32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <math.h>

static const char* LOG="C:\\pg2\\ovl_log.txt";
static void stg(const char* s){
    HANDLE hf=CreateFileA(LOG,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}
static void clr(){ HANDLE hf=CreateFileA(LOG,GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0); if(hf!=INVALID_HANDLE_VALUE) CloseHandle(hf); }
static bool rd(uintptr_t a, void* out, size_t n){
    SIZE_T r=0; return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)a,out,n,&r)&&r==n;
}
static bool like_list(uintptr_t obj){
    if(!obj||obj<0x10000) return false;
    int32_t sz=0; uintptr_t its=0, vt=0;
    if(!rd(obj,&vt,8)) return false;
    if(rd(obj+0x18,&sz,4) && rd(obj+0x10,&its,8)) return sz>=0&&sz<65536&&its>0x10000&&!(its&7);
    return false;
}
static bool live(float f){ return f==f && f>-2e5f && f<2e5f; }

static float g_view[16]; static bool g_hasview=false; static float g_campos[3];
static float g_viewc[8][16]; static float g_camc[8][3]; static int g_nviewc=0;
static float g_vpfull[8][16]; static int g_nvpfull=0;   // real world->clip view-proj matrices
static int g_curview=0;
static float g_bestfov=66.0f;
static struct E{ int id; float x,y,z,w; } g_ents[256]; static int g_ne=0;
static int g_sw=1920, g_sh=1080; static float g_fov=66.0f;
static int g_offx=0, g_offy=0;                 // game window client origin on screen (title bar offset)
static uintptr_t g_sim=0; static uintptr_t g_runner=0;
static HWND g_ovl=NULL;                        // overlay window (fwd decl)
static volatile LONG g_run=1;
static volatile int debugged=0;

static void mul4(const float a[16],const float b[16],float o[16]){
    for(int r=0;r<4;r++) for(int c=0;c<4;c++){ float s=0; for(int k=0;k<4;k++) s+=a[r*4+k]*b[k*4+c]; o[r*4+c]=s; }
}

static void scan_view(){
    g_nviewc=0; g_nvpfull=0; g_hasview=false;
    MEMORY_BASIC_INFORMATION mbi; uintptr_t base=0;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok=(uintptr_t)mbi.BaseAddress;
        if(mbi.State==MEM_COMMIT && mbi.Protect==PAGE_READWRITE){
            const unsigned char* pb=(const unsigned char*)ok;
            size_t sz=mbi.RegionSize; if(sz>16ULL*1024*1024) sz=16ULL*1024*1024;
            for(size_t i=0;i+64<sz;i+=16){
                const float* m=(const float*)(pb+i);
                // candidate 1: full view-projection world->clip (real camera render matrix):
                // perspective (|m11|>0.1), finite, translation populated, m15 ~ 0
                float allfin = m[0]==m[0]&&m[5]==m[5]&&m[10]==m[10]&&m[11]==m[11]&&m[12]==m[12]&&m[13]==m[13]&&m[14]==m[14];
                if(allfin && fabsf(m[11])>0.1f && fabsf(m[15])<1e-3f
                   && fabsf(m[12])<3e5f && fabsf(m[13])<3e5f && fabsf(m[14])<3e5f
                   && fabsf(m[0])>0.01f && (m[5]>0.2f&&m[5]<4e6f)){
                    if(g_nvpfull<8) memcpy(g_vpfull[g_nvpfull++],m,64);
                }
                // candidate 2: orthonormal pose transform (backup)
                if(!(m[15]==1.0f && m[13]>0.5f&&m[13]<20.0f && fabsf(m[12])<2e4f && fabsf(m[14])<2e4f)) continue;
                float c0=m[0]*m[0]+m[4]*m[4]+m[8]*m[8];
                float c1=m[1]*m[1]+m[5]*m[5]+m[9]*m[9];
                float c2=m[2]*m[2]+m[6]*m[6]+m[10]*m[10];
                if((c0>0.7f&&c0<1.3f)&&(c1>0.7f&&c1<1.3f)&&(c2>0.7f&&c2<1.3f)&&g_nviewc<8){
                    memcpy(g_viewc[g_nviewc],m,64); g_camc[g_nviewc][0]=m[12];g_camc[g_nviewc][1]=m[13];g_camc[g_nviewc][2]=m[14]; g_nviewc++; 
                }
            }
        }
        if(!mbi.RegionSize) break;
        base=ok+mbi.RegionSize;
        if(base>0x7FFFFFFF00000000ULL) break;
    }
    if(g_nviewc>0){ memcpy(g_view,g_viewc[0],64); g_campos[0]=g_camc[0][0];g_campos[1]=g_camc[0][1];g_campos[2]=g_camc[0][2]; }
    if(g_nvpfull>0) g_hasview=true;
}

static void refresh_entities(){
    g_ne=0;
    uintptr_t ml=0; if(g_sim) rd(g_sim+0x168,&ml,8);
    uintptr_t mArr=0; int32_t mCount=0;
    if(ml) rd(ml+0x18,&mArr,8);
    if(ml) rd(ml+0x20,&mCount,4);
    if(mCount>32768) mCount=32768;
    if(!mArr) return;
    for(int i=0;i<mCount && g_ne<250;i++){
        int hash=0; intptr_t key=0; uintptr_t meta=0;
        uintptr_t e=mArr+0x20+(uintptr_t)i*24;
        rd(e,&hash,4); if(hash<0) continue;
        intptr_t nxt=0; rd(e+4,&nxt,4); if(nxt==-1) continue;
        rd(e+8,&key,8); rd(e+16,&meta,8);
        if(meta<0x10000||(meta&7)) continue;
        uintptr_t inst=0; rd(meta+0xF0,&inst,8);
        if(inst<0x10000||(inst&7)) continue;
        uintptr_t bArr=0; rd(inst+0x70,&bArr,8);
        int bLen=0; if(bArr>=0x10000) rd(bArr+0x18,&bLen,4); if(bLen<0||bLen>64)bLen=0;
        float best[3]={0,0,0}; int bestScore=0;
        for(int bi=0; bi<bLen; bi++){
            uintptr_t bev=0; rd(bArr+0x20+(uintptr_t)bi*8,&bev,8);
            if(bev<0x10000||(bev&7)) continue;
            // NetworkTransform holds _transform(+0xA0, ptr) and _renderPosition(+0xB4, Vector3).
            // Read the render pos directly at the fixed offset; other behaviour types are
            // rejected by the plausible-target filter. This is exact, not a byte guess.
            uintptr_t tf=0; rd(bev+0xA0,&tf,8);
            if(tf<0x10000||(tf&7)) continue;         // must look like a Transform ptr
            float f[3]={0,0,0}; rd(bev+0xB4,f,12);
            if(!live(f[0])||!live(f[1])||!live(f[2])||f[1]<0.5f||f[1]>60||fabsf(f[0])>1e5f||fabsf(f[2])>1e5f) continue;
            float d2=f[0]*f[0]+f[1]*f[1]+f[2]*f[2];
            if(d2>2&&d2<1e6f){ int sc=0; if(f[1]>2&&f[1]<20)sc+=100; if(fabsf(f[0])>2)sc++; if(fabsf(f[2])>2)sc++;
                if(sc>bestScore){ best[0]=f[0];best[1]=f[1];best[2]=f[2];bestScore=sc; } }
        }
        if(bestScore>=102){
            if(fabsf(best[1]-5.0f)<0.01f && fabsf(best[0]-best[2])<0.01f) continue;
            bool dup=false; for(int k=0;k<g_ne;k++){ float dx=g_ents[k].x-best[0],dy=g_ents[k].y-best[1],dz=g_ents[k].z-best[2]; if(dx*dx+dy*dy+dz*dz<0.25f){dup=true;break;} }
            if(dup) continue;
            g_ents[g_ne].id=(int)key; g_ents[g_ne].x=best[0]; g_ents[g_ne].y=best[1]; g_ents[g_ne].z=best[2];
            if(g_hasview){ float dx=best[0]-g_campos[0],dy=best[1]-g_campos[1],dz=best[2]-g_campos[2]; g_ents[g_ne].w=sqrtf(dx*dx+dy*dy+dz*dz); } else g_ents[g_ne].w=-1;
            g_ne++;
        }
    }
}

static int proj_p(const float vp[16], float x,float y,float z,float&sx,float&sy){
    float cx=vp[0]*x+vp[4]*y+vp[8]*z+vp[12];
    float cy=vp[1]*x+vp[5]*y+vp[9]*z+vp[13];
    float cw=vp[3]*x+vp[7]*y+vp[11]*z+vp[15];
    if(cw<0.01f||cw!=cw) return 0;
    sx=(1.0f+cx/cw)*0.5f*(float)g_sw;
    sy=(1.0f-cy/cw)*0.5f*(float)g_sh;
    if(sx<-5.0f||sx>(float)g_sw+5.0f||sy<-5.0f||sy>(float)g_sh+5.0f) return 0; // must be onscreen
    return 1;
}

// find the game window's client origin on screen (windowed + title bar shifts it).
// Draw coords are in the game client space 0..g_sw,g_sh; adding this offset maps them
// to the actual screen position where the game paints. This fixes the ~31px misalign.
static void update_window_offset(){
    HWND game=nullptr;
    EnumWindows([](HWND h,LPARAM lp)->BOOL{
        DWORD pid=0; GetWindowThreadProcessId(h,&pid);
        if(pid==GetCurrentProcessId() && IsWindowVisible(h)){
            char t[32]={0}; GetWindowTextA(h,t,31);
            if(t[0] && strcmp(t,"PG2 ESP")!=0){ *(HWND*)lp=h; return FALSE; }
        }
        return TRUE;
    },(LPARAM)&game);
    if(game){ POINT p={0,0}; if(ClientToScreen(game,&p)){ g_offx=p.x; g_offy=p.y; } }
    // keep the overlay pinned exactly over the game client so projected coords align 1:1
    if(g_ovl && (g_offx||g_offy)){
        SetWindowPos(g_ovl,HWND_TOPMOST,g_offx,g_offy,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
}
// count onscreen entities + spread (stddev of dist-to-center). Copy of pg2esp's score.
static int score_proj(const float vp[16], const E*ents,int ne,float*cent){
    int on=0; double dsum=0,dsum2=0;
    for(int i=0;i<ne;i++){
        float sx,sy; int r=proj_p(vp,ents[i].x,ents[i].y,ents[i].z,sx,sy);
        if(r){ on++; double dd=sqrt((sx-g_sw*0.5)*(sx-g_sw*0.5)+(sy-g_sh*0.5)*(sy-g_sh*0.5)); dsum+=dd; dsum2+=dd*dd; }
    }
    if(cent){ if(on>1){ double mean=dsum/on; *cent=(float)sqrt(dsum2/on-mean*mean); } else *cent=0; }
    return on;
}
// picks the best (view, composition, FOV). Score = onscreen count + spread PLUS a strong
// physical camera bonus: the entity CLOSEST to this candidate camera (the local player for a
// real game camera) must project near screen centre. Stray prop/player transforms won't have a
// centred nearest target, so this reliably rejects non-camera poses and picks the real camera.
static void calibrate_vp(float* out_vp){
    float aspect=(float)g_sw/(float)g_sh;
    int bestOn=0; float bestScore=0; int did=false; memcpy(out_vp,g_view,64);
    // PRIORITY 1: real world->clip view-proj matrices from the game's render. These already
    // contain the correct camera view+projection, so use them DIRECTLY (no FOV composition).
    // The real camera is the one that projects the entities best.
    for(int pi=0; pi<g_nvpfull; pi++){
        float cent=0; int on=score_proj(g_vpfull[pi],g_ents,g_ne,&cent);
        if(on<2) continue; // reject degenerate matrices that project <2 enemies onscreen
        float comp=(float)on*100.0f + (cent>0?cent:0.0f);
        if(comp>bestScore || (bestOn==0 && comp>0)){ bestOn=on; bestScore=comp; did=true; memcpy(out_vp,g_vpfull[pi],64); g_bestfov=-1; }
    }
    int nviews = g_nviewc>0?g_nviewc:1;
    // only apply the camera bonus per-view when we have real cached views (g_camc is only
    // valid alongside g_viewc). When g_nviewc==0 fall back to the safe ovl16 behaviour.
    int nidx=-1; bool haveCam = (g_nviewc>0);
    for(int vi=0; vi<nviews; vi++){
        const float* V = vi<g_nviewc? g_viewc[vi] : g_view;
        float camX=0,camY=0,camZ=0; if(haveCam){ camX=g_camc[vi][0];camY=g_camc[vi][1];camZ=g_camc[vi][2]; }
        if(haveCam){ // nearest entity to THIS candidate camera = local player (for the real camera)
            float ndd=1e18f; nidx=-1;
            for(int k=0;k<g_ne;k++){ float dx=g_ents[k].x-camX,dy=g_ents[k].y-camY,dz=g_ents[k].z-camZ; float d=dx*dx+dy*dy+dz*dz; if(d<ndd){ndd=d;nidx=k;} }
        }
        for(int fi=0; fi<9; fi++){ // 60..100, matching pg2esp
            float fov=60.0f+fi*5.0f; float frad=fov*3.14159265f/180.0f; float f=1.0f/tanf(frad*0.5f);
            float p[16]={0}; p[0]=f/aspect; p[5]=f; p[10]=-1.001f; p[11]=-1.001f; p[15]=0.0f;
            float a[16],b[16]; mul4(p,V,a); mul4(V,p,b);
            float* cs[2]={a,b};
            for(int cc=0; cc<2; cc++){
                float cent=0; int on=score_proj(cs[cc],g_ents,g_ne,&cent);
                float comp=(float)on*100.0f + (cent>0?cent:0.0f);
                if(nidx>=0){ // camera bonus: nearest entity must land near screen centre
                    float hx,hy; if(proj_p(cs[cc],g_ents[nidx].x,g_ents[nidx].y,g_ents[nidx].z,hx,hy)){
                        float dxc=hx-g_sw*0.5f, dyc=hy-g_sh*0.5f; float rad=sqrtf(dxc*dxc+dyc*dyc);
                        if(rad<(float)g_sw*0.22f) comp+=60.0f;
                    }
                }
                if(comp>bestScore || (bestOn==0 && comp>0)){ bestOn=on; bestScore=comp; did=true; memcpy(out_vp,cs[cc],64); g_bestfov=fov; }
            }
        }
    }
    (void)did;
}

static HDC g_memdc=NULL; static HBITMAP g_membmp=NULL; static BITMAPINFO g_bi; static void* g_bits=NULL;

static LRESULT CALLBACK ovl_wnd(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_ERASEBKGND) return 1;
    if(m==WM_DESTROY){ g_ovl=NULL; return 0; }
    return DefWindowProcW(h,m,w,l);
}

static void draw_overlay(){
    if(!g_ovl) return;
    int w=g_sw,h=g_sh;
    HDC sdc=GetDC(NULL);                       // screen DC
    if(!g_memdc) g_memdc=CreateCompatibleDC(sdc);
    if(!g_bits){
        memset(&g_bi,0,sizeof(g_bi));
        g_bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); g_bi.bmiHeader.biWidth=w; g_bi.bmiHeader.biHeight=-h;
        g_bi.bmiHeader.biPlanes=1; g_bi.bmiHeader.biBitCount=32; g_bi.bmiHeader.biCompression=BI_RGB;
        g_membmp=CreateDIBSection(g_memdc,&g_bi,DIB_RGB_COLORS,&g_bits,NULL,0);
        SelectObject(g_memdc,g_membmp);
    }
    // clear all pixels to transparent (ARGB 0)
    memset(g_bits,0,(size_t)w*h*4);



    int drawn=0;
    float vp[16]; memcpy(vp,g_view,64);
    if(g_hasview && g_ne>0){ calibrate_vp(vp); }
    int local=-1; float bd=1e18f; for(int i=0;i<g_ne;i++) if(g_ents[i].w>=0&&g_ents[i].w<bd){bd=g_ents[i].w;local=i;}
    if(g_hasview){

        // one-shot projection debug
        if(!debugged && g_ne>0 && g_hasview){
            debugged=true; int di=(local==0)?1:0; if(di>=g_ne)di=0;
            float cx=vp[0]*g_ents[di].x+vp[4]*g_ents[di].y+vp[8]*g_ents[di].z+vp[12];
            float cw=vp[3]*g_ents[di].x+vp[7]*g_ents[di].y+vp[11]*g_ents[di].z+vp[15];
            char t[300]; sprintf(t,"dbg: cam=(%.1f,%.1f,%.1f) FOV=%.1f vp=[%.3f %.3f %.3f %.3f|%.3f %.3f %.3f %.3f|%.3f %.3f %.3f %.3f|%.3f %.3f %.3f %.3f]\n",
               g_campos[0],g_campos[1],g_campos[2],g_fov,
               vp[0],vp[1],vp[2],vp[3],vp[4],vp[5],vp[6],vp[7],vp[8],vp[9],vp[10],vp[11],vp[12],vp[13],vp[14],vp[15]);
            stg(t);
            for(int ei=0; ei<g_ne && ei<6; ei++){
                float hx,hy,fx,fy; int ok1=proj_p(vp,g_ents[ei].x,g_ents[ei].y,g_ents[ei].z,hx,hy); int ok2=proj_p(vp,g_ents[ei].x,g_ents[ei].y-1.8f,g_ents[ei].z,fx,fy);
                char tt[130]; sprintf(tt,"  ent#%d pos=(%.1f,%.1f,%.1f) proj=%d (%.0f,%.0f)",ei,g_ents[ei].x,g_ents[ei].y,g_ents[ei].z,ok1,hx,hy); stg(tt);
            }
        }
        for(int i=0;i<g_ne;i++){
            if(i==local) continue;
            float hx,hy,fx,fy;
            if(!proj_p(vp,g_ents[i].x,g_ents[i].y,g_ents[i].z,hx,hy)) continue;
            if(!proj_p(vp,g_ents[i].x,g_ents[i].y-1.8f,g_ents[i].z,fx,fy)) continue;
            float top=hy<fy?hy:fy, bot=hy<fy?fy:hy;
            float hei=bot-top, wdth=hei*0.5f;
            if(hei<2.0f) hei=20.0f;
            // hard-clamp the box to the screen so a degenerate projection can never
            // drive a runaway pixel loop (left/t huge-negative -> hang/crash)
            // overlay window is re-positioned over the game client (g_offx,g_offy) so draw
            // coords are already in the game client space -> no further shift needed
            int left=(int)(hx-wdth*0.5f); if(left<0)left=0; if(left>=g_sw)left=g_sw-1;
            int right=(int)(hx+wdth*0.5f); if(right>g_sw-1)right=g_sw-1; if(right<0)right=0;
            int t=(int)top; if(t<0)t=0; if(t>=g_sh)t=g_sh-1;
            int b=(int)bot; if(b>g_sh-1)b=g_sh-1; if(b<0)b=0;
            if(right<left)right=left; if(b<t)b=t;
            drawn++;
            for(int yy=t;yy<=b;yy++){ BYTE* row=(BYTE*)g_bits+(size_t)yy*g_sw*4; for(int xx=left;xx<=right;xx++){
                BYTE* px=row+(size_t)xx*4;
                if(yy==t||yy==b||xx==left||xx==right){ px[0]=0;px[1]=0;px[2]=255;px[3]=255; }
                else { px[2]=255; px[3]=60; }  // faint fill
            }}
        }
    }
    // status HUD (always, proves render + live state). Write drawn count into the log once/s
    { static long lastD=0; if((InterlockedIncrement(&lastD)&7)==0){ char t[64]; sprintf(t,"drawn=%d\n",drawn); stg(t); }
      for(int yy=0; yy<18 && yy<g_sh; yy++){ for(int xx=0; xx<24 && xx<g_sw; xx++){
          BYTE* px=(BYTE*)g_bits+((size_t)yy*g_sw+xx)*4; px[0]=0;px[1]=255;px[2]=0;px[3]=200; } } }
    POINT pt={0,0}; SIZE sz={w,h}; POINT src={0,0};
    BLENDFUNCTION bf={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    HDC wdc=GetDC(g_ovl);
    UpdateLayeredWindow(g_ovl,wdc,&pt,&sz,g_memdc,&src,0,&bf,ULW_ALPHA);
    ReleaseDC(g_ovl,wdc);
    ReleaseDC(NULL,sdc);
}

static uintptr_t find_runner_sim(void){
    HMODULE ga=nullptr;
    for(int i=0;i<600 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga) return 0;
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
    if(!dasms||!aimg||!icnt||!icls||!clsn||!iname) return 0;
    void* nr=nullptr; uintptr_t sim=0;
    for(int attempt=0; attempt<360 && !sim; attempt++){
        size_t n=0; void* const* asms=(void* const*)dasms(nullptr,&n);
        void* fusion=nullptr;
        for(size_t a=0;a<n;a++){ void* img=aimg(asms[a]); const char* in=img?iname(img):""; if(in&&strstr(in,"Fusion.Runtime")){fusion=img;break;} }
        if(fusion && !nr){ size_t cn=icnt(fusion); if(cn>600000)cn=600000; for(size_t i=0;i<cn;i++){ void* c=icls(fusion,i); if(!c)continue; const char* nm=clsn(c); if(nm&&strcmp(nm,"NetworkRunner")==0){nr=c;break;} } }
        if(nr){
            uintptr_t instVal=0;
            for(int ofs=0; ofs<0x300; ofs+=8){ uintptr_t Q=0; if(!rd((uintptr_t)nr+ofs,&Q,8))continue; if(Q<0x10000||(Q&7))continue; uintptr_t v=0; if(rd(Q+0x20,&v,8)){ if(like_list(v)){ instVal=v; break; } } }
            if(instVal){ int32_t sz=0; uintptr_t items=0; rd(instVal+0x18,&sz,4); rd(instVal+0x10,&items,8); uintptr_t r=0; if(sz>0)rd(items+0x20,&r,8); uintptr_t sm=0; if(r)rd(r+0x58,&sm,8); if(sm>=0x10000){ sim=sm; g_runner=r; } }
        }
        if(!sim) Sleep(250);
    }
    return sim;
}

static DWORD WINAPI OvlThread(LPVOID){
    WNDCLASSEXW wc={0}; wc.cbSize=sizeof(WNDCLASSEXW); wc.lpfnWndProc=ovl_wnd;
    wc.hInstance=GetModuleHandle(NULL); wc.lpszClassName=L"PG2EspOvl";
    RegisterClassExW(&wc);
    g_ovl=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT,
        L"PG2EspOvl",L"PG2 ESP",WS_POPUP,0,0,g_sw,g_sh,GetDesktopWindow(),NULL,GetModuleHandle(NULL),NULL);
    if(g_ovl){
        SetWindowPos(g_ovl,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        ShowWindow(g_ovl,SW_SHOW); stg("overlay ok\n");
    }
    DWORD lastLog=GetTickCount(); int faults=0;
    while(g_run && faults<12){ // SEH guard: a page fault here must never crash the game
        __try {
        MSG msg;
        while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){ TranslateMessage(&msg); DispatchMessageW(&msg); }
        SetWindowPos(g_ovl,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        update_window_offset();
        scan_view();
        refresh_entities();
        // if no sim or no entities this pass and it's been a while, re-locate the sim
        // (survives map/round changes where the runner is recreated)
        // re-derive sim by PURE MEMORY from the cached runner (no il2cpp calls on ticks:
        // calling the managed runtime from this external thread faults the game).
        if(!g_sim && g_runner){ uintptr_t ns=0; if(rd(g_runner+0x58,&ns,8)&&ns>=0x10000) g_sim=ns; }
        if(!g_sim){
            static DWORD lastRel=0;
            if(GetTickCount()-lastRel>6000){ lastRel=GetTickCount(); uintptr_t ns=find_runner_sim(); if(ns) g_sim=ns; }
        }
        if(g_ovl) draw_overlay();
        DWORD now=GetTickCount();
        if(now-lastLog>2500){ char t[96]; sprintf(t,"tick vpfull=%d view=%d ents=%d ovl=%d fov=%.0f\n",g_nvpfull,(int)g_hasview,(int)g_ne,(g_ovl!=NULL),g_bestfov); stg(t); lastLog=now; }
        if((GetAsyncKeyState(VK_END)&0x8000)||(GetAsyncKeyState(VK_ESCAPE)&0x8000)) break;
        Sleep(20);
        }/*__try*/ __except(EXCEPTION_EXECUTE_HANDLER){
            unsigned long long code=(unsigned long long)(GetExceptionCode());
            char c[96]; sprintf(c,"FAULT code=0x%llX faults=%d\n",code,(int)(faults+1)); stg(c);
            faults++; Sleep(50);
        }
    }
    if(g_ovl) DestroyWindow(g_ovl);
    stg("overlay stopped\n");
    return 0;
}

static DWORD WINAPI SetupThread(LPVOID){
    g_sw=GetSystemMetrics(SM_CXSCREEN); g_sh=GetSystemMetrics(SM_CYSCREEN);
    g_sim=find_runner_sim();
    if(!g_sim){ stg("no runner/sim\n"); }
    else { char b[80]; sprintf(b,"sim=0x%llX screen=%d x %d\n",(unsigned long long)g_sim,g_sw,g_sh); stg(b); }
    CreateThread(nullptr,0,OvlThread,nullptr,0,nullptr);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); clr(); CreateThread(nullptr,0,SetupThread,nullptr,0,nullptr); }
    return TRUE;
}
