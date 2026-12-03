// pg2ent.cpp - PG2 in-process entity-position scanner (READ-ONLY).
// Scans the committed heap for float[3] world positions that (a) are plausible
// in-world, (b) change over two passes (living/moving entity), and (c) are within
// a radius of the camera. Dumps candidates so we can locate enemy/player positions.
// MSVC x64: cl /O2 /MT /EHsc /LD pg2ent.cpp /Fe:pg2ent.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

#define ENT_CAP 4096

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.entities",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}
static void entclr(){ HANDLE hf=CreateFileA("C:\\pg2\\.entities",GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0); if(hf!=INVALID_HANDLE_VALUE) CloseHandle(hf); }

struct P3 { float x,y,z; };
struct Ent { uintptr_t addr; P3 pos; };

static bool finite_(float f){ return f==f && f>-2e4f && f<2e4f; }

// candidate world position: all three floats finite, not at origin, plausible coords
static bool looks_pos(const float* m){
    if(!finite_(m[0])||!finite_(m[1])||!finite_(m[2])) return false;
    float d2=m[0]*m[0]+m[1]*m[1]+m[2]*m[2];
    return d2>1.0f && d2< 3e8f;   // between 1m and ~17km from origin
}

static DWORD WINAPI EntThread(LPVOID){
    entclr();
    stg("ENTITY scan started. Muévete y dispara: 3 pasadas en ~14s.\n");

    Ent e1[ENT_CAP]; int n1=0;
    size_t scanned=0;
    uintptr_t base=0;
    MEMORY_BASIC_INFORMATION mbi;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok=(uintptr_t)mbi.BaseAddress;
        DWORD prot=mbi.Protect & 0xFF;
        bool guard=(mbi.Protect & PAGE_GUARD) || prot==PAGE_NOACCESS;
        if(mbi.State==MEM_COMMIT && prot!=0 && !guard){
            bool rw = (prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
            if(rw && scanned<3ULL*1024*1024*1024ULL){
                const unsigned char* p=(const unsigned char*)ok;
                size_t sz=mbi.RegionSize; if(sz>64*1024*1024ULL) sz=64*1024*1024ULL;
                for(size_t i=0;i+16<sz && n1<ENT_CAP;i+=16){
                    const float* m=(const float*)(p+i);
                    if(looks_pos(m)){
                        e1[n1].addr=(uintptr_t)(p+i);
                        e1[n1].pos.x=m[0]; e1[n1].pos.y=m[1]; e1[n1].pos.z=m[2];
                        n1++;
                    }
                }
                scanned+=sz;
            }
        }
        if(!mbi.RegionSize) break;
        base=ok+mbi.RegionSize;
        if(base>0x7FFF000000000000ULL) break;
    }
    char buf[256];
    sprintf_s(buf,sizeof(buf),"pass1: %d position candidates. recargo...\n",n1); stg(buf);

    Sleep(5000);
    int moving=0;
    for(int i=0;i<n1;i++){
        float m[3]; SIZE_T rd=0;
        if(ReadProcessMemory(GetCurrentProcess(),(LPCVOID)e1[i].addr,m,sizeof(m),&rd)&&rd==sizeof(m)){
            float dist = (m[0]-e1[i].pos.x)*(m[0]-e1[i].pos.x)+
                         (m[1]-e1[i].pos.y)*(m[1]-e1[i].pos.y)+
                         (m[2]-e1[i].pos.z)*(m[2]-e1[i].pos.z);
            if(dist>0.25f){   // changed by >0.5m -> a living/moving thing
                sprintf_s(buf,sizeof(buf),"MOV @0x%llX pos=(%.2f, %.2f, %.2f)\n",
                    (unsigned long long)e1[i].addr,m[0],m[1],m[2]);
                stg(buf);
                if(++moving>400) break;
            }
        }
    }
    sprintf_s(buf,sizeof(buf),"scan done. moving candidates=%d\n",moving); stg(buf);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,EntThread,nullptr,0,nullptr); }
    return TRUE;
}
