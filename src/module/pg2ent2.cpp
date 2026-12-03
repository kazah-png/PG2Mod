// pg2ent2.cpp - PG2 in-process entity scan ANCHORED to the camera position.
// First recovers the live camera view-matrix position; then scans the heap for
// world positions that are (a) plausible, (b) moving between passes, and
// (c) within CAM_RADIUS m of the camera. This filters the near-player entities.
// Pure memory reads, no il2cpp calls.
// MSVC: cl /O2 /MT /EHsc /LD pg2ent2.cpp /Fe:pg2ent2.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

#define CAM_RADIUS 200.0f
#define ENT_CAP 8192

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.ent2",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}
static void clr(){ HANDLE hf=CreateFileA("C:\\pg2\\.ent2",GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0); if(hf!=INVALID_HANDLE_VALUE) CloseHandle(hf); }

struct P3{ float x,y,z; };
struct Ent{ uintptr_t addr; P3 pos; };

static bool finite_(float f){ return f==f && f>-1e4f && f<1e4f; }
static bool looks_pose(const float*m){
    if(!finite_(m[12])||!finite_(m[13])||!finite_(m[14])) return false;
    float len=m[12]*m[12]+m[13]*m[13]+m[14]*m[14];
    if(!(len>25.0f)||!(len<1e9f)) return false;
    float c0=m[0]*m[0]+m[4]*m[4]+m[8]*m[8];
    float c1=m[1]*m[1]+m[5]*m[5]+m[9]*m[9];
    float c2=m[2]*m[2]+m[6]*m[6]+m[10]*m[10];
    return (c0>0.7f&&c0<1.3f)&&(c1>0.7f&&c1<1.3f)&&(c2>0.7f&&c2<1.3f);
}
static bool looks_pos(const float*m){
    return finite_(m[0])&&finite_(m[1])&&finite_(m[2]);
}

// find a moving-view-matrix position near where the camera currently is
static bool find_camera(float out[3]){
    MEMORY_BASIC_INFORMATION mbi; uintptr_t base=0; size_t scanned=0;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok=(uintptr_t)mbi.BaseAddress;
        DWORD prot=mbi.Protect & 0xFF;
        bool guard=(mbi.Protect&PAGE_GUARD)||prot==PAGE_NOACCESS;
        if(mbi.State==MEM_COMMIT && prot!=0 && !guard){
            bool rw=(prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
            if(rw && scanned<2ULL*1024*1024*1024ULL){
                const unsigned char*p=(const unsigned char*)ok;
                size_t sz=mbi.RegionSize; if(sz>64*1024*1024ULL) sz=64*1024*1024ULL;
                for(size_t i=0;i+64<sz;i+=16){
                    const float*m=(const float*)(p+i);
                    if(looks_pose(m)){ out[0]=m[12]; out[1]=m[13]; out[2]=m[14]; return true; }
                }
                scanned+=sz;
            }
        }
        if(!mbi.RegionSize) break; base=ok+mbi.RegionSize;
        if(base>0x7FFF000000000000ULL) break;
    }
    return false;
}

static DWORD WINAPI EntThread(LPVOID){
    clr();
    float cam[3]={0,0,0};
    if(find_camera(cam)){ char b[128]; sprintf_s(b,sizeof(b),"camera pos=(%.2f,%.2f,%.2f)\n",cam[0],cam[1],cam[2]); stg(b); }
    else { stg("camera not found (will scan whole box)\n"); }

    Ent e1[ENT_CAP]; int n1=0;
    size_t scanned=0; uintptr_t base=0; MEMORY_BASIC_INFORMATION mbi;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok=(uintptr_t)mbi.BaseAddress;
        DWORD prot=mbi.Protect & 0xFF;
        bool guard=(mbi.Protect&PAGE_GUARD)||prot==PAGE_NOACCESS;
        if(mbi.State==MEM_COMMIT && prot!=0 && !guard){
            bool rw=(prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
            if(rw && scanned<3ULL*1024*1024*1024ULL){
                const unsigned char*p=(const unsigned char*)ok;
                size_t sz=mbi.RegionSize; if(sz>64*1024*1024ULL) sz=64*1024*1024ULL;
                for(size_t i=0;i+16<sz && n1<ENT_CAP;i+=16){
                    const float*m=(const float*)(p+i);
                    if(looks_pos(m)){
                        float dx=m[0]-cam[0], dy=m[1]-cam[1], dz=m[2]-cam[2];
                        float d2=dx*dx+dy*dy+dz*dz;
                        if(d2<CAM_RADIUS*CAM_RADIUS){
                            e1[n1].addr=(uintptr_t)(p+i);
                            e1[n1].pos.x=m[0]; e1[n1].pos.y=m[1]; e1[n1].pos.z=m[2];
                            n1++;
                        }
                    }
                }
                scanned+=sz;
            }
        }
        if(!mbi.RegionSize) break; base=ok+mbi.RegionSize;
        if(base>0x7FFF000000000000ULL) break;
    }
    char b[96];
    sprintf_s(b,sizeof(b),"pass1 near-camera candidates=%d. recargo...\n",n1); stg(b);
    Sleep(5000);
    int moving=0;
    for(int i=0;i<n1;i++){
        float m[3]; SIZE_T rd=0;
        if(ReadProcessMemory(GetCurrentProcess(),(LPCVOID)e1[i].addr,m,sizeof(m),&rd)&&rd==sizeof(m)){
            float d=(m[0]-e1[i].pos.x)*(m[0]-e1[i].pos.x)+(m[1]-e1[i].pos.y)*(m[1]-e1[i].pos.y)+(m[2]-e1[i].pos.z)*(m[2]-e1[i].pos.z);
            if(d>0.5f){
                sprintf_s(b,sizeof(b),"MOV @0x%llX (%.2f, %.2f, %.2f) addr+off\n",(unsigned long long)e1[i].addr,m[0],m[1],m[2]);
                stg(b);
                if(++moving>200) break;
            }
        }
    }
    sprintf_s(b,sizeof(b),"done. nearby moving=%d\n",moving); stg(b);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EntThread,nullptr,0,nullptr); }
    return TRUE;
}
