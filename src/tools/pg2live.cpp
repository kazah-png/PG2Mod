// pg2live.cpp - find the LIVE camera VIEW matrix externally (READ-ONLY, no admin)
// A Unity view matrix = orthonormal 3x3 rotation + a translation = -camera pos.
// Two-pass: candidates whose values CHANGE while the camera moves are live views.
// MSVC x64: cl /nologo /O2 /MT /EHsc /W3 pg2live.cpp /Fe:pg2live.exe /link psapi.lib
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>

static DWORD FindProc(const char* name){
    DWORD pid=0; HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(s==INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32 pe; pe.dwSize=sizeof(pe);
    if(Process32First(s,&pe)) do{ if(!_stricmp(pe.szExeFile,name)){ pid=pe.th32ProcessID; break; } }while(Process32Next(s,&pe));
    CloseHandle(s); return pid;
}
static HANDLE hp;
static bool Rd(void* dst,uint64_t a,size_t n){ SIZE_T r=0; return ReadProcessMemory(hp,(LPCVOID)a,dst,n,&r)&&r==n; }

struct C{ uint64_t addr; unsigned long long key; float m[16]; float cam[3]; };

// orthonormal 3x3 check over 9 floats starting at base (treat as 3 cols of 3)
static bool Ortho3(const float* p){
    auto ln=[&](int a,int b,int c){ float x=p[a],y=p[b],z=p[c]; return sqrtf(x*x+y*y+z*z); };
    float L0=ln(0,1,2),L1=ln(3,4,5),L2=ln(6,7,8);
    if(!(L0>0.95f&&L0<1.05f)||!(L1>0.95f&&L1<1.05f)||!(L2>0.95f&&L2<1.05f)) return false;
    float d01=p[0]*p[3]+p[1]*p[4]+p[2]*p[5];
    float d02=p[0]*p[6]+p[1]*p[7]+p[2]*p[8];
    float d12=p[3]*p[6]+p[4]*p[7]+p[5]*p[8];
    if(d01>0.03f||d01<-0.03f||d02>0.03f||d02<-0.03f||d12>0.03f||d12<-0.03f) return false;
    return true;
}
static unsigned long long Key(const float*m){
    unsigned long long k=1469598103934665603ULL;
    for(int i=0;i<16;i++){ int q=(int)(m[i]*7.77f); k^=(unsigned)q; k*=1099511628211ULL; }
    return k;
}

// try to interpret as view: rotation in upper-left 3x3 (row- or col-major), translation
// in right column or bottom row; return 3x3 index + valid rotation + cam pos.
static bool TryView(const float* m, float* camOut){
    // column-major: rot = m0..2, m4..6, m8..10 ; t = m12..14
    float ccol[9]={m[0],m[1],m[2], m[4],m[5],m[6], m[8],m[9],m[10]};
    float tcol[3]={m[12],m[13],m[14]};
    float crot0[9]; for(int i=0;i<9;i++) crot0[i]=ccol[i];
    // row-major: rot = m0..11 ; t = col3 (m3,m7,m11)
    float crow[9]={m[0],m[4],m[8], m[1],m[5],m[9], m[2],m[6],m[10]};
    float trow[3]={m[3],m[7],m[11]};
    float t1=sqrtf(tcol[0]*tcol[0]+tcol[1]*tcol[1]+tcol[2]*tcol[2]);
    float t2=sqrtf(trow[0]*trow[0]+trow[1]*trow[1]+trow[2]*trow[2]);
    bool useC = Ortho3(crot0) && t1>0.5f && t1<300000.0f;
    bool useR = Ortho3(crow) && t2>0.5f && t2<300000.0f;
    if(!useC && !useR) return false;
    if(useC){ camOut[0]=-tcol[0];camOut[1]=-tcol[1];camOut[2]=-tcol[2]; }
    else    { camOut[0]=-trow[0];camOut[1]=-trow[1];camOut[2]=-trow[2]; }
    return true;
}

int main(){
    printf("==== PG2 LIVE view-matrix scanner (two-pass) ====\n");
    DWORD pid=FindProc("Pixel Gun 2.exe");
    if(!pid){ printf("[!] no juego abierto\n"); getchar(); return 1; }
    hp=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
    if(!hp){ printf("[!] OpenProcess %u\n",GetLastError()); getchar(); return 1; }
    printf("[*] pid=%u  pass 1 (mover la camara)...\n",pid);

    std::vector<C> pass1;
    std::vector<BYTE> buf; uint64_t addr=0;
    while(addr<(1ULL<<47)){
        MEMORY_BASIC_INFORMATION mbi;
        if(!VirtualQueryEx(hp,(LPCVOID)addr,&mbi,sizeof(mbi))) break;
        uint64_t sz=mbi.RegionSize;
        bool ok=mbi.State==MEM_COMMIT && !(mbi.Protect&PAGE_GUARD) &&
                (mbi.Protect==PAGE_READWRITE||mbi.Protect==PAGE_EXECUTE_READWRITE);
        if(ok){
            const size_t CH=1<<20; buf.resize(CH+80);
            for(uint64_t off=0; off<sz; off+=CH){
                size_t take=(size_t)((sz-off)<CH?(sz-off):CH);
                if(!Rd(buf.data(),addr+off,take+sizeof(float)*16)) continue;
                for(size_t j=0; j+64<=take; j+=4){
                    float* m=(float*)(buf.data()+j);
                    float cam[3];
                    if(TryView(m,cam)){
                        C c; c.addr=addr+off+j; c.key=Key(m); memcpy(c.m,m,64); memcpy(c.cam,cam,12);
                        pass1.push_back(c); j+=16*4-4;
                    }
                }
            }
        }
        addr=(uint64_t)mbi.BaseAddress+sz;
    }
    printf("[*] candidatas pass1: %zu\n",pass1.size());

    // dedupe within 8KB
    struct A{ uint64_t addr; unsigned long long key; };
    std::vector<A> uniq;
    for(auto&c:pass1){ bool s=false; for(auto&u:uniq) if(c.addr>u.addr?(c.addr-u.addr)<8192:(u.addr-c.addr)<8192){s=true;break;} if(!s) uniq.push_back({c.addr,c.key}); }
    printf("[*] unicas: %zu\n",uniq.size());

    if(uniq.empty()){ printf("[!] nada. el juego esta en partida? camara moviendose?\n"); CloseHandle(hp); getchar(); return 0; }

    printf("[*] esperando 1.5s (mantene moviendo la camara)...\n");
    Sleep(1500);
    printf("[*] pass 2...\n");
    std::vector<C> live;
    for(auto&a:uniq){
        float m[16], cam[3];
        if(Rd(&m,a.addr,64) && TryView(m,cam) && Key(m)!=a.key){
            C c; c.addr=a.addr; c.key=a.key; memcpy(c.m,m,64); memcpy(c.cam,cam,12);
            live.push_back(c);
        }
    }
    printf("[*] VIVAS (view matrices que cambian): %zu\n",live.size());
    for(size_t i=0;i<(live.size()<12?live.size():12);i++){
        printf("### VIEW[%zu] @0x%llX  camPos=(%.1f, %.1f, %.1f)\n",i,
               (unsigned long long)live[i].addr,(double)live[i].cam[0],(double)live[i].cam[1],(double)live[i].cam[2]);
        printf("    %.4f %.4f %.4f %.4f\n",(double)live[i].m[0],(double)live[i].m[1],(double)live[i].m[2],(double)live[i].m[3]);
        printf("    %.4f %.4f %.4f %.4f\n",(double)live[i].m[4],(double)live[i].m[5],(double)live[i].m[6],(double)live[i].m[7]);
        printf("    %.4f %.4f %.4f %.4f\n",(double)live[i].m[8],(double)live[i].m[9],(double)live[i].m[10],(double)live[i].m[11]);
        printf("    %.4f %.4f %.4f %.4f\n",(double)live[i].m[12],(double)live[i].m[13],(double)live[i].m[14],(double)live[i].m[15]);
    }
    printf("\n[*] listo.\n");
    CloseHandle(hp); getchar(); return 0;
}
