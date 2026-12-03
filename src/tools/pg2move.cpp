// pg2move.cpp - find moving entities (players) externally by diff-scanning Vector3s
// Two snapshots; keep 3-float triplets that CHANGE and are in world bounds.
// MSVC x64: cl /O2 /MT /EHsc /W3 pg2move.cpp /Fe:pg2move.exe /link psapi.lib
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>

static DWORD FindProc(const char* n){DWORD p=0;HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(s==INVALID_HANDLE_VALUE)return 0;PROCESSENTRY32 pe;pe.dwSize=sizeof(pe);if(Process32First(s,&pe))do{if(!_stricmp(pe.szExeFile,n)){p=pe.th32ProcessID;break;}}while(Process32Next(s,&pe));CloseHandle(s);return p;}
static HANDLE hp;
static bool Rd(void*d,uint64_t a,size_t n){SIZE_T r=0;return ReadProcessMemory(hp,(LPCVOID)a,d,n,&r)&&r==n;}

struct V3{double x,y,z;};
struct Cand{uint64_t addr;V3 a,b;bool ok;};

static bool vfin(const float*v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
static bool inb(const float*v){float x=v[0],y=v[1],z=v[2];if(x<-9000||x>9000||z<-9000||z>9000)return false;if(y<-300||y>3000)return false;return true;}
static bool moved(const float*a,const float*b){float dx=a[0]-b[0],dy=a[1]-b[1],dz=a[2]-b[2];double l=std::sqrt((double)(dx*dx+dy*dy+dz*dz));return l>0.08&&l<3000;}

// snapshot all valid world-bounded Vector3s in writable memory
static std::vector<Cand> snap(){
    std::vector<Cand> out;std::vector<BYTE> buf;uint64_t addr=0;
    while(addr<(1ULL<<47)){
        MEMORY_BASIC_INFORMATION mbi;
        if(!VirtualQueryEx(hp,(LPCVOID)addr,&mbi,sizeof(mbi)))break;
        uint64_t sz=mbi.RegionSize;
        bool ok=mbi.State==MEM_COMMIT && !(mbi.Protect&PAGE_GUARD) && (mbi.Protect==PAGE_READWRITE||mbi.Protect==PAGE_EXECUTE_READWRITE);
        if(ok){ const size_t CH=1<<20; buf.resize(CH+16);
            for(uint64_t off=0;off<sz;off+=CH){
                size_t take=(size_t)((sz-off)<CH?(sz-off):CH);
                if(!Rd(buf.data(),addr+off,take+12))continue;
                for(size_t j=0;j+12<=take;j+=4){float*v=(float*)(buf.data()+j);if(vfin(v)&&inb(v)){Cand c;c.addr=addr+off+j;c.a.x=v[0];c.a.y=v[1];c.a.z=v[2];out.push_back(c);}}
            }
        }
        addr=(uint64_t)mbi.BaseAddress+sz;
    }
    return out;
}

int main(){printf("==== PG2 movement scanner (two-snapshot) ====\n");DWORD pid=FindProc("Pixel Gun 2.exe");if(!pid){printf("[!] no juego\n");getchar();return 1;}hp=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);if(!hp){printf("[!] open %u\n",GetLastError());getchar();return 1;}printf("[*] pid=%u snap A (moverte)...\n",pid);auto A=snap();printf("[*] A=%zu. espera 700ms...\n",A.size());Sleep(700);auto B=snap();printf("[*] B=%zu. diffs moviles...\n",B.size());
    std::vector<Cand> movedc;
    // match by address proximity and report those that moved
    size_t bi=0;
    for(auto&a:A){float f[3]={(float)a.a.x,(float)a.a.y,(float)a.a.z};while(bi<B.size()&&B[bi].addr<a.addr)bi++;for(size_t k=bi;k<B.size()&&k<bi+6;k++){float g[3]={(float)B[k].a.x,(float)B[k].a.y,(float)B[k].a.z};if(B[k].addr==a.addr&&moved(f,g)){Cand c=a;c.b.x=B[k].a.x;c.b.y=B[k].a.y;c.b.z=B[k].a.z;c.ok=true;movedc.push_back(c);break;}}}
    // dedupe by 4KB cluster, keep the delta
    std::vector<Cand> uniq;
    for(auto&c:movedc){bool s=false;for(auto&u:uniq)if(c.addr>u.addr?(c.addr-u.addr)<4096:(u.addr-c.addr)<4096){s=true;break;}if(!s)uniq.push_back(c);}
    std::sort(uniq.begin(),uniq.end(),[](const Cand&x,const Cand&y){return x.addr<y.addr;});
    printf("[*] clusters que se mueven: %zu\n\n",uniq.size());
    for(size_t i=0;i<(uniq.size()<60?uniq.size():60);i++){auto&c=uniq[i];printf("MOVE[%02zu] @0x%llX  (%.1f, %.1f, %.1f) -> (%.1f, %.1f, %.1f)\n",i,(unsigned long long)c.addr,c.a.x,c.a.y,c.a.z,c.b.x,c.b.y,c.b.z);}
    printf("\n[*] listo.\n");CloseHandle(hp);getchar();return 0;
}
