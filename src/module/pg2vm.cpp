// pg2vm.cpp - PG2 in-process live view-matrix scanner (READ-ONLY, no il2cpp calls).
// Pure VirtualQuery + memory reads. Locates the camera view-projection matrix
// (changes when the camera moves) and dumps the derived camera position.
// MSVC x64: cl /O2 /MT /EHsc /LD pg2vm.cpp /Fe:pg2vm.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.vm",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}
static void vmclr(){ HANDLE hf=CreateFileA("C:\\pg2\\.vm",GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0); if(hf!=INVALID_HANDLE_VALUE) CloseHandle(hf); }

// candidate: a float[16] whose translation column is finite & plausible, i.e. a
// camera pose matrix. We tag by the translation+one orientation value.
struct Cand { uintptr_t addr; float pos[3]; unsigned char sig; };

static bool finite_(float f){ return f==f && f>-1e9f && f<1e9f; }

static bool looks_like_cam(const float* m){
    // m[12..14] = translation (camera world pos). Must be finite & plausible.
    if(!finite_(m[12])||!finite_(m[13])||!finite_(m[14])) return false;
    float len = m[12]*m[12]+m[13]*m[13]+m[14]*m[14];
    if(!(len>25.0f) || !(len<1e9f)) return false;   // not at origin / not absurd
    // require a proper 3x3 rotation (rows roughly orthonormal, |basis vectors|~1)
    float c0=m[0]*m[0]+m[4]*m[4]+m[8]*m[8];
    float c1=m[1]*m[1]+m[5]*m[5]+m[9]*m[9];
    float c2=m[2]*m[2]+m[6]*m[6]+m[10]*m[10];
    return (c0>0.7f&&c0<1.3f)&&(c1>0.7f&&c1<1.3f)&&(c2>0.7f&&c2<1.3f);
}

static DWORD WINAPI VmThread(LPVOID){
    vmclr();
    stg("VM scanner started. Mueve la camara dentro del juego, recargo en 6s.\n");
    Sleep(6000);

    // pass 1: collect candidates with a signature
    Cand first[2048]; int n1=0;
    size_t scanned=0;
    uintptr_t base=0;
    MEMORY_BASIC_INFORMATION mbi;
    while(VirtualQuery((void*)base,&mbi,sizeof(mbi))){
        uintptr_t ok = (uintptr_t)mbi.BaseAddress;
        DWORD prot = mbi.Protect & 0xFF;
        bool guard_noaccess = (mbi.Protect & PAGE_GUARD) || prot==PAGE_NOACCESS;
        if(mbi.State==MEM_COMMIT && prot!=0 && !guard_noaccess){
            bool rw = (prot==PAGE_READWRITE||prot==PAGE_READONLY||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_READ);
            if(rw && scanned < 3ULL*1024*1024*1024ULL){
                const unsigned char* p=(const unsigned char*)ok;
                size_t sz=mbi.RegionSize; if(sz>64*1024*1024ULL) sz=64*1024*1024ULL;
                for(size_t i=0;i+64<sz && n1<1200;i+=16){
                    const float* m=(const float*)(p+i);
                    if(looks_like_cam(m)){
                        Cand* c=&first[n1];
                        c->addr=(uintptr_t)(p+i);
                        c->pos[0]=m[12]; c->pos[1]=m[13]; c->pos[2]=m[14];
                        c->sig=(unsigned char)( (unsigned)(m[0]*1000) ^ (unsigned)(m[5]*1000) ^ (unsigned)(m[10]*1000) );
                        n1++;
                    }
                }
                scanned += sz;
            }
        }
        if(!mbi.RegionSize) break;
        base = ok + mbi.RegionSize;
        if(base > 0x7FFFFFFF00000000ULL) break;
    }

    // pass 2: reread same addresses, keep those whose contents changed
    stg("pass1 done. recargo...\n");
    Sleep(4000);
    char buf[256];
    int n2=0;
    for(int i=0;i<n1;i++){
        float m[16];
        SIZE_T rd=0;
        if(ReadProcessMemory(GetCurrentProcess(),(LPCVOID)first[i].addr,m,sizeof(m),&rd) && rd==sizeof(m)){
            unsigned char sig=(unsigned char)( (unsigned)(m[0]*1000) ^ (unsigned)(m[5]*1000) ^ (unsigned)(m[10]*1000) );
            if(sig!=first[i].sig){                     // changed -> live camera
                stg("LIVE cam found. dump:\n");
                sprintf_s(buf,sizeof(buf),"vm@0x%llX pos=(%.2f,%.2f,%.2f)\n",
                    (unsigned long long)first[i].addr,m[12],m[13],m[14]);
                stg(buf);
                // dump the full 16 floats for validation
                sprintf_s(buf,sizeof(buf),"  M: %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f %.3f\n",
                    m[0],m[1],m[2],m[3],m[4],m[5],m[6],m[7],m[8],m[9],m[10],m[11],m[12],m[13],m[14],m[15]);
                stg(buf);
                // append a few frames (camera moved between passes -> live)
                for(int k=0;k<6;k++){
                    Sleep(400);
                    float m2[16]; SIZE_T r2;
                    if(ReadProcessMemory(GetCurrentProcess(),(LPCVOID)first[i].addr,m2,sizeof(m2),&r2)&&r2==sizeof(m2)){
                        sprintf_s(buf,sizeof(buf),"  frame pos=(%.2f,%.2f,%.2f)\n",m2[12],m2[13],m2[14]);
                        stg(buf);
                    }
                }
                n2++;
            }
        }
    }
    buf[0]=0;
    sprintf_s(buf,sizeof(buf),"scan done. live candidates=%d\n",n2); stg(buf);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,VmThread,nullptr,0,nullptr); }
    return TRUE;
}
