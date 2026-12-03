// pg2probe.cpp - try each slot value as a domain; report which yields valid assemblies+images
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
static DWORD FindProc(const char* n){DWORD p=0;HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(s==INVALID_HANDLE_VALUE)return 0;PROCESSENTRY32 pe;pe.dwSize=sizeof(pe);if(Process32First(s,&pe))do{if(!_stricmp(pe.szExeFile,n)){p=pe.th32ProcessID;break;}}while(Process32Next(s,&pe));CloseHandle(s);return p;}
static HANDLE hp;
static bool R64(uint64_t a,uint64_t*o){SIZE_T r=0;return ReadProcessMemory(hp,(LPCVOID)a,o,8,&r)&&r==8;}
static bool RStr(uint64_t a,char*b,size_t n){SIZE_T r=0;if(!ReadProcessMemory(hp,(LPCVOID)a,b,n,&r))return 0;b[n-1]=0;for(size_t i=0;i<r;i++)if(!b[i])return (int)i;return (int)r;}
static uint64_t GA=0;
int main(){
    setbuf(stdout,NULL);
    DWORD pid=FindProc("Pixel Gun 2.exe");
    if(!pid){printf("[!] no juego\n");getchar();return 1;}
    hp=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
    if(!hp){printf("[!] open %u\n",GetLastError());getchar();return 1;}
    HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
    MODULEENTRY32 me; me.dwSize=sizeof(me);
    if(Module32First(s,&me))do{ if(!_stricmp(me.szModule,"GameAssembly.dll")){ GA=(uint64_t)me.modBaseAddr; break; } }while(Module32Next(s,&me));
    CloseHandle(s);
    if(!GA){printf("[!] no GameAssembly\n");getchar();return 1;}
    printf("[*] pid=%u GA=0x%llX\n",pid,(unsigned long long)GA);

    uint64_t win=GA+0xC86DF00;
    for(int slot=0;slot<32;slot++){
        uint64_t dom=0; if(!R64(win+slot*8,&dom)||dom==0) continue;
        // test as domain: [dom+0]=assemblies list, [dom+8]=end
        uint64_t L=0,E=0; if(!R64(dom+0,&L)||!R64(dom+8,&E)) continue;
        if(L==0||E<L) continue;
        uint64_t count=(E-L)/8;
        if(count<1||count>800) continue;
        // validate first assembly -> image readable + name
        uint64_t as=0; if(!R64(L,&as)||as==0) continue;
        uint64_t img=0; if(!R64(as+0,&img)||img==0) continue;
        uint64_t nm=0; if(!R64(img+0,&nm)||nm==0) continue;
        char nb[128]; int n=RStr(nm,nb,sizeof(nb));
        printf("[CANDIDATE] slot[%d]=0x%llX  count=%llu  img0.name=\"%s\"\n",
            slot,(unsigned long long)dom,(unsigned long long)count, n?(nb[0]?nb:"(empty)"):"(unreadable)");
        if(n&&nb[0]){
            printf("   IMAGES: ");
            for(uint64_t i=0;i<count && i<12;i++){
                uint64_t a=0; if(R64(L+i*8,&a)&&a){uint64_t im=0;if(R64(a,&im)){char b[64];int k=RStr(im,b,sizeof(b));printf("[%s] ",k&&b[0]?b:"-");}}
            }
            printf("\n");
        }
    }
    printf("[*] fin.\n");
    CloseHandle(hp); getchar(); return 0;
}
