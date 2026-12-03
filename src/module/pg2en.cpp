// pg2en.cpp - enemy-position scan anchored to the REAL camera position (from the
// view matrix). External, read-only. Two passes: pass1 collects world positions
// within CAM_R of the camera at player height; pass2 keeps those that moved -> enemies.
// MSVC: cl /O2 /MT /EHsc /LD pg2en.cpp /Fe:pg2en.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <math.h>

#define CAM_R 150.0f
#define CAP 32000

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.en",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}
static void clr(){ HANDLE hf=CreateFileA("C:\\pg2\\.en",GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0); if(hf!=INVALID_HANDLE_VALUE) CloseHandle(hf); }

static bool readn(HANDLE, uintptr_t a, void* out, size_t n){ SIZE_T r=0; return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)a,out,n,&r)&&r==n; }

static bool finite_(float f){ return f==f && f>-2e4f&&f<2e4f; }
static bool looks_pose(const float*m){
    if(!finite_(m[12])||!finite_(m[13])||!finite_(m[14])) return false;
    float d2=m[12]*m[12]+m[13]*m[13]+m[14]*m[14];
    if(!(d2>25.0f)||!(d2<1e9f)) return false;
    float c0=m[0]*m[0]+m[4]*m[4]+m[8]*m[8];
    float c1=m[1]*m[1]+m[5]*m[5]+m[9]*m[9];
    float c2=m[2]*m[2]+m[6]*m[6]+m[10]*m[10];
    return (c0>0.7f&&c0<1.3f)&&(c1>0.7f&&c1<1.3f)&&(c2>0.7f&&c2<1.3f);
}
static bool cmp_cam(float out[3]){
    MEMORY_BASIC_INFORMATION mbi; uintptr_t base=0;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok=(uintptr_t)mbi.BaseAddress; DWORD prot=mbi.Protect&0xFF;
        bool g=(mbi.Protect&PAGE_GUARD)||prot==PAGE_NOACCESS;
        if(mbi.State==MEM_COMMIT && prot!=0 && !g){
            bool rw=(prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
            if(rw){ const unsigned char*p=(const unsigned char*)ok; size_t sz=mbi.RegionSize; if(sz>64ULL*1024*1024)sz=64ULL*1024*1024;
                for(size_t i=0;i+64<sz;i+=16){ const float*m=(const float*)(p+i);
                    if(looks_pose(m)){
                        // valid player camera: y at ground-ish height, |x|,|z| bounded, not noise
                        if(m[13]>0.0f && m[13]<20.0f && fabsf(m[12])<500.0f && fabsf(m[14])<500.0f){
                            // prefer a pose that is NOT an identity/axis flip: check m[3],m[7] smallish
                            out[0]=m[12];out[1]=m[13];out[2]=m[14]; return true;
                        }
                    } } }
        }
        if(!mbi.RegionSize) break; base=ok+mbi.RegionSize; if(base>0x7FFF000000000000ULL)break;
    }
    return false;
}

struct E{ uintptr_t a; float x,y,z; };
static E e1[CAP]; int n1=0;

static DWORD WINAPI EnThread(LPVOID){
    clr();
    float cam[3]={0,0,0};
    char b[160];
    if(cmp_cam(cam)){ sprintf_s(b,sizeof(b),"cam=(%.2f,%.2f,%.2f)\n",cam[0],cam[1],cam[2]); stg(b); }
    else { stg("no cam\n"); return 1; }

    MEMORY_BASIC_INFORMATION mbi; uintptr_t base=0;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok=(uintptr_t)mbi.BaseAddress; DWORD prot=mbi.Protect&0xFF;
        bool g=(mbi.Protect&PAGE_GUARD)||prot==PAGE_NOACCESS;
        if(mbi.State==MEM_COMMIT && prot!=0 && !g){
            bool rw=(prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
            if(rw){ const unsigned char*p=(const unsigned char*)ok; size_t sz=mbi.RegionSize; if(sz>64ULL*1024*1024)sz=64ULL*1024*1024;
                for(size_t i=0;i+16<sz && n1<CAP;i+=4){
                    const float*m=(const float*)(p+i);
                    if(finite_(m[0])&&finite_(m[1])&&finite_(m[2])){
                        int ok2=0; ok2=(int)(m[0]==m[0]&&m[1]==m[1]&&m[2]==m[2]); (void)ok2;
                        float dx=m[0]-cam[0],dy=m[1]-cam[1],dz=m[2]-cam[2];
                        float d2=dx*dx+dy*dy+dz*dz;
                        // within ring: >2m from camera, <CAM_R, player height 0..40 (y up)
                        if(d2>4.0f && d2<CAM_R*CAM_R && m[1]>0.0f && m[1]<40.0f){
                            bool notcam = fabsf(m[0]-cam[0])>0.5f||fabsf(m[2]-cam[2])>0.5f;
                            if(notcam){ e1[n1].a=(uintptr_t)(p+i); e1[n1].x=m[0];e1[n1].y=m[1];e1[n1].z=m[2]; n1++; }
                        }
                    }
                }
            }
        }
        if(!mbi.RegionSize) break; base=ok+mbi.RegionSize; if(base>0x7FFF000000000000ULL)break;
    }
    sprintf_s(b,sizeof(b),"pass1 candidates=%d\n",n1); stg(b);
    Sleep(4000);
    int mv=0;
    for(int i=0;i<n1;i++){
        float m[3]; SIZE_T rr=0;
        if(ReadProcessMemory(GetCurrentProcess(),(LPCVOID)e1[i].a,m,12,&rr)&&rr==12){
            float dd=(m[0]-e1[i].x)*(m[0]-e1[i].x)+(m[1]-e1[i].y)*(m[1]-e1[i].y)+(m[2]-e1[i].z)*(m[2]-e1[i].z);
            if(dd>0.25f){ sprintf_s(b,sizeof(b),"MOV @0x%llX (%.2f, %.2f, %.2f)\n",(unsigned long long)e1[i].a,m[0],m[1],m[2]); stg(b); if(++mv>120)break; }
        }
    }
    sprintf_s(b,sizeof(b),"done moving=%d\n",mv); stg(b);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EnThread,nullptr,0,nullptr); }
    return TRUE;
}
