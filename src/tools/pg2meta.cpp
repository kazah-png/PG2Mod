// pg2meta.cpp - parse CodeRegistration (u32 count + ptr) + list codeGenModules names (read-only)
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
static const unsigned long long CODEREG_ABS = 0x189A70C70ULL;
static const unsigned long long PREF = 0x180000000ULL;
static HANDLE hp;
static bool Q(uint64_t a, uint64_t& v){ SIZE_T r=0; v=0; return ReadProcessMemory(hp,(LPCVOID)a,&v,8,&r)&&r==8; }
static bool U32(uint64_t a, unsigned& v){ SIZE_T r=0; v=0; return ReadProcessMemory(hp,(LPCVOID)a,&v,4,&r)&&r==4; }
static DWORD FP(const char* n){ DWORD p=0; HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0); PROCESSENTRY32 e; e.dwSize=sizeof(e); if(Process32First(s,&e))do{ if(!_stricmp(e.szExeFile,n)){ p=e.th32ProcessID; break; } }while(Process32Next(s,&e)); CloseHandle(s); return p; }
static bool InModule(uint64_t ga, uint64_t x){ return x>ga+0x1000ULL && x<ga+0x20000000ULL; }
int main(int argc, char** argv){
    printf("PG2 CodeRegistration + codegen modules\n");
    DWORD pid = FP("Pixel Gun 2.exe");
    if(!pid){ printf("no game running\n"); getchar(); return 1; }
    hp = OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ, FALSE, pid);
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32, pid);
    MODULEENTRY32 me; me.dwSize = sizeof(me); uint64_t ga = 0;
    if(Module32First(sn,&me))do{ if(!_stricmp(me.szModule,"GameAssembly.dll")) ga=(uint64_t)me.modBaseAddr; }while(Module32Next(sn,&me));
    CloseHandle(sn);
    printf("GA base=0x%llX\n", (unsigned long long)ga);
    uint64_t co = ga + (CODEREG_ABS - PREF);
    printf("CodeReg VA=0x%llX\n", (unsigned long long)co);
    unsigned c[64]; uint64_t p[64]; int n = 0;
    for(int i=0;i<64;i++){ unsigned x; uint64_t y; if(!U32(co+i*16,x)) break; Q(co+i*16+8,y); c[i]=x; p[i]=y; n++; }
    uint64_t modPtr = 0; unsigned modCnt = 0; int lastIdx = -1;
    for(int i=0;i<n;i++){
        printf("  [%2d] count=%-8u ptr=0x%llX %s\n", i, c[i], (unsigned long long)p[i], InModule(ga,p[i])?"<in-module>":"");
        if(InModule(ga,p[i]) && c[i]>0 && c[i]<4000){ modPtr=p[i]; modCnt=c[i]; lastIdx=i; }
    }
    printf("\n[*] codeGenModules (last valid, entry %d) @0x%llX count=%u\n", lastIdx, (unsigned long long)modPtr, modCnt);
    if(modPtr){
        unsigned lim = modCnt<512?modCnt:512;
        for(unsigned i=0;i<lim;i++){
            uint64_t mdc=0; Q(modPtr + i*8, mdc);
            if(!mdc || !InModule(ga,mdc)) continue;
            uint64_t modBase = mdc;
            // Il2CppCodeGenModule layout (x64): [0]=moduleName(char*) [8]=methodPointers [16]=adjustorThunks [24]=nameToIndexMap...
            // v39 may differ; try several candidate offsets for a readable ASCII name pointer
            char nm[96]={0};
            for(int off=0; off<80; off+=8){
                uint64_t nptr=0; Q(modBase+off, nptr);
                if(InModule(ga,nptr)){ }
                SIZE_T rr=0; char tmp[96]={0};
                if(nptr && ReadProcessMemory(hp,(LPCVOID)nptr,tmp,95,&rr) && rr){
                    int ascii=1; for(int k=0;k<(int)rr;k++){ unsigned char ch=tmp[k]; if(!( (ch>=32&&ch<127) || ch==0 || ch=='.' || ch=='_' )) { ascii=0; break; } }
                    if(ascii && strchr(tmp,'.') && rr>3){ memcpy(nm,tmp,sizeof(nm)); break; }
                }
            }
            printf("  mod[%u] 0x%llX ", i, (unsigned long long)modBase);
            printf("'%s'\n", nm[0]?nm:"(no readable name)");
        }
    }
    CloseHandle(hp);
    printf("done. press key.\n");
    getchar(); return 0;
}
