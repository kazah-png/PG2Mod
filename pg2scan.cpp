// pg2scan.cpp - two-pass: find LIVE camera matrix (one that CHANGES between snapshots) (READ-ONLY)
// MSVC x64: cl /nologo /O2 /MT /EHsc /W3 pg2scan.cpp /Fe:pg2scan.exe /link psapi.lib
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <cmath>
#include <unordered_map>

static DWORD FindProc(const char* name){
    DWORD pid=0; HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(s==INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32 pe; pe.dwSize=sizeof(pe);
    if(Process32First(s,&pe)) do{ if(!_stricmp(pe.szExeFile,name)){ pid=pe.th32ProcessID; break; } }while(Process32Next(s,&pe));
    CloseHandle(s); return pid;
}
static HANDLE hp;
static bool Rd(void* dst,uint64_t a,size_t n){ SIZE_T r=0; return ReadProcessMemory(hp,(LPCVOID)a,dst,n,&r)&&r==n; }

struct RigidInfo{ uint64_t addr; unsigned long long key; float m[16]; };

static bool IsRigid(const float* m){
    for (int i=0;i<16;i++) if(!std::isfinite(m[i])) return false;
    if (!(fabs(m[12])<1e-2f && fabs(m[13])<1e-2f && fabs(m[14]-1.0f)<1e-2f && fabs(m[15])<1e-2f)) return false;
    auto len=[](float a,float b,float c){ return sqrtf(a*a+b*b+c*c); };
    float r0[3]={m[0],m[4],m[8]}, r1[3]={m[1],m[5],m[9]}, r2[3]={m[2],m[6],m[10]};
    float L0=len(r0[0],r0[1],r0[2]), L1=len(r1[0],r1[1],r1[2]), L2=len(r2[0],r2[1],r2[2]);
    if (!(L0>0.98f&&L0<1.02f)||!(L1>0.98f&&L1<1.02f)||!(L2>0.98f&&L2<1.02f)) return false;
    float d01=r0[0]*r1[0]+r0[1]*r1[1]+r0[2]*r1[2];
    float d02=r0[0]*r2[0]+r0[1]*r2[1]+r0[2]*r2[2];
    float d12=r1[0]*r2[0]+r1[1]*r2[1]+r1[2]*r2[2];
    return (d01>-0.02f&&d01<0.02f)&&(d02>-0.02f&&d02<0.02f)&&(d12>-0.02f&&d12<0.02f);
}
static unsigned long long Key(const float*m){
    unsigned long long k=1469598103934665603ULL;
    for(int i=0;i<16;i++){ unsigned q=(unsigned)(m[i]*1000.0f); k^=q; k*=1099511628211ULL; }
    return k;
}

int main(){
    printf("==== PG2 LIVE camera scanner (two-pass) ====\n");
    DWORD pid=FindProc("Pixel Gun 2.exe");
    if(!pid){ printf("[!] no juego\n"); getchar(); return 1; }
    hp=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
    if(!hp){ printf("[!] OpenProcess %u\n",GetLastError()); getchar(); return 1; }
    printf("[*] pid=%u pass 1...\n",pid);

    // pass 1: collect rigid candidates
    std::vector<RigidInfo> cand; std::vector<BYTE> buf;
    uint64_t addr=0;
    while(addr<(1ULL<<47)){
        MEMORY_BASIC_INFORMATION mbi;
        if(!VirtualQueryEx(hp,(LPCVOID)addr,&mbi,sizeof(mbi))) break;
        uint64_t sz=mbi.RegionSize;
        bool ok=mbi.State==MEM_COMMIT && !(mbi.Protect&PAGE_GUARD) &&
                (mbi.Protect==PAGE_READWRITE||mbi.Protect==PAGE_EXECUTE_READWRITE);
        if(ok){
            const size_t CH=1<<20; buf.resize(CH+64);
            for(uint64_t off=0; off<sz; off+=CH){
                size_t take=(size_t)((sz-off)<CH?(sz-off):CH);
                if(!Rd(buf.data(),addr+off,take+sizeof(float)*16)) continue;
                for(size_t j=0; j+64<=take; j+=4){
                    float* m=(float*)(buf.data()+j);
                    if(IsRigid(m)){
                        RigidInfo r; r.addr=addr+off+j; r.key=Key(m); memcpy(r.m,m,sizeof(r.m));
                        cand.push_back(r); j+=16*4-4;
                    }
                }
            }
        }
        addr=(uint64_t)mbi.BaseAddress+sz;
    }
    printf("[*] rigidas candidatas pass1: %zu\n",cand.size());

    // snapshot of which addrs have which key (dedupe by 16KB)
    struct A{ uint64_t addr; unsigned long long key; };
    std::vector<A> uniq; 
    for(auto&c:cand){ bool s=false; for(auto&u:uniq) if(c.addr>u.addr?(c.addr-u.addr)<16384:(u.addr-c.addr)<16384){s=true;break;} if(!s){ A a{c.addr,c.key}; uniq.push_back(a);} }
    printf("[*] unicas pass1: %zu\n",uniq.size());

    printf("[*] esperando 1.5s para que el render cambie (mantene la camara moviendose)...\n");
    Sleep(1500);
    printf("[*] pass 2...\n");

    // pass 2: re-read same addrs, keep those whose key CHANGED (live)
    std::vector<A> live; 
    for(auto&a:uniq){
        float m[16];
        if(Rd(&m,a.addr,sizeof(m))){
            if(IsRigid(m) && Key(m)!=a.key){ live.push_back(a); }
        }
    }
    printf("[*] VIVAS (cambiaron): %zu\n",live.size());
    for(size_t i=0;i<live.size() && i<10;i++){
        float m[16]; Rd(&m,live[i].addr,sizeof(m));
        float t0=m[3],t1=m[7],t2=m[11];
        float Rx[3]={m[0],m[1],m[2]},Ry[3]={m[4],m[5],m[6]},Rz[3]={m[8],m[9],m[10]};
        float cx=-(Rx[0]*t0+Ry[0]*t1+Rz[0]*t2);
        float cy=-(Rx[1]*t0+Ry[1]*t1+Rz[1]*t2);
        float cz=-(Rx[2]*t0+Ry[2]*t1+Rz[2]*t2);
        printf("### LIVE[%zu] @0x%llX  camPos=(%.1f, %.1f, %.1f)\n",i,(unsigned long long)live[i].addr,cx,cy,cz);
        printf("   %.3f %.3f %.3f %.3f\n",m[0],m[1],m[2],m[3]);
        printf("   %.3f %.3f %.3f %.3f\n",m[4],m[5],m[6],m[7]);
        printf("   %.3f %.3f %.3f %.3f\n",m[8],m[9],m[10],m[11]);
        printf("   %.3f %.3f %.3f %.3f\n",m[12],m[13],m[14],m[15]);
    }
    printf("\n[*] listo.\n");
    CloseHandle(hp); getchar(); return 0;
}
