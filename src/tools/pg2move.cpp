// pg2move.cpp - find moving entities (players) externally.
// Two full snapshot passes with a single global delay, then a linear two-pointer
// merge over tight world-bounded Vector3s. Fast enough to finish in ~30s.
// Report -> C:\Users\kzh\pg2move_result.txt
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

struct P{ uint64_t addr; float x,y,z; };
static bool inbounded(const float*v){
    if(!(std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]))) return false;
    float x=v[0],y=v[1],z=v[2];
    if(x<-2000||x>2000||z<-2000||z>2000) return false;
    if(y<-200||y>400) return false;
    return true;
}
static bool moved(const float*a,const float*b){
    float dx=a[0]-b[0],dy=a[1]-b[1],dz=a[2]-b[2];
    double l=std::sqrt((double)(dx*dx+dy*dy+dz*dz));
    return l>0.15 && l<2000;
}

// one full scan -> sorted-by-addr bounded Vector3s
static std::vector<P> snap(){
    std::vector<P> out; std::vector<BYTE> buf; uint64_t addr=0;
    while(addr<(1ULL<<47)){
        MEMORY_BASIC_INFORMATION mbi;
        if(!VirtualQueryEx(hp,(LPCVOID)addr,&mbi,sizeof(mbi))) break;
        uint64_t sz=mbi.RegionSize;
        bool ok=mbi.State==MEM_COMMIT && !(mbi.Protect&PAGE_GUARD) &&
                (mbi.Protect==PAGE_READWRITE||mbi.Protect==PAGE_EXECUTE_READWRITE);
        if(ok){
            const size_t CH=4<<20; buf.resize(CH+16);
            for(uint64_t off=0; off<sz; off+=CH){
                size_t take=(size_t)((sz-off)<CH?(sz-off):CH);
                if(!Rd(buf.data(),addr+off,take+12)){ Sleep(2); continue; }
                for(size_t j=0;j+12<=take;j+=4){
                    float* v=(float*)(buf.data()+j);
                    if(inbounded(v)) out.push_back({addr+off+j, v[0],v[1],v[2]});
                }
                Sleep(2);
            }
        }
        addr=(uint64_t)mbi.BaseAddress+sz;
    }
    return out;
}

int main(){
    setbuf(stdout, NULL);
    SetPriorityClass(GetCurrentProcess(), IDLE_PRIORITY_CLASS);
    printf("==== PG2 movement scanner (two-pass, idle) ====\n");
    DWORD pid=FindProc("Pixel Gun 2.exe");
    if(!pid){ printf("[!] no juego\n"); getchar(); return 1; }
    hp=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
    if(!hp){ printf("[!] open %u\n",GetLastError()); getchar(); return 1; }
    printf("[*] pid=%u pass A (moverte)...\n",pid);
    auto A=snap(); printf("[*] A=%zu\n",A.size());
    Sleep(1000);
    printf("[*] pass B...\n");
    auto B=snap(); printf("[*] B=%zu\n",B.size());

    std::vector<P> mov;
    size_t i=0,j=0;
    while(i<A.size()&&j<B.size()){
        if(A[i].addr<B[j].addr){ i++; }
        else if(B[j].addr<A[i].addr){ j++; }
        else {
            float a3[3]={A[i].x,A[i].y,A[i].z}, b3[3]={B[j].x,B[j].y,B[j].z};
            if(moved(a3,b3)) mov.push_back(B[j]);
            i++; j++;
        }
    }
    printf("[*] moviles=%zu\n",mov.size());

    // dedupe by 4KB cluster
    std::vector<P> uniq;
    for(auto&c:mov){ bool s=false; for(auto&u:uniq) if(c.addr>u.addr?(c.addr-u.addr)<4096:(u.addr-c.addr)<4096){s=true;break;} if(!s)uniq.push_back(c); }
    std::sort(uniq.begin(),uniq.end(),[](const P&x,const P&y){return x.addr<y.addr;});

    FILE* fout=fopen("C:\\Users\\kzh\\pg2move_result.txt","w");
    if(fout){
        fprintf(fout,"PG2 moving clusters=%zu\n",uniq.size());
        for(size_t k=0;k<(uniq.size()<200?uniq.size():200);k++){
            fprintf(fout,"MOVE[%04zu] @0x%llX  (%.1f, %.1f, %.1f)\n",
                k,(unsigned long long)uniq[k].addr,(double)uniq[k].x,(double)uniq[k].y,(double)uniq[k].z);
        }
        fflush(fout); fclose(fout);
        printf("[+] reporte -> C:\\Users\\kzh\\pg2move_result.txt\n");
    }
    printf("[*] listo.\n");
    CloseHandle(hp); getchar(); return 0;
}
