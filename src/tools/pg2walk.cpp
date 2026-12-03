// pg2walk.cpp - external IL2CPP object walk: domain -> assemblies -> images
// Uses the decoded global slot (GameAssembly.base + 0xC86DF04) that holds the
// current domain, from il2cpp_domain_get's `mov rax,[rip+...]`.
// MSVC x64: cl /O2 /MT /EHsc /W3 pg2walk.cpp /Fe:pg2walk.exe /link psapi.lib
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static DWORD FindProc(const char* n){DWORD p=0;HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(s==INVALID_HANDLE_VALUE)return 0;PROCESSENTRY32 pe;pe.dwSize=sizeof(pe);if(Process32First(s,&pe))do{if(!_stricmp(pe.szExeFile,n)){p=pe.th32ProcessID;break;}}while(Process32Next(s,&pe));CloseHandle(s);return p;}
static HANDLE hp;
static bool R64(uint64_t a,uint64_t*out){SIZE_T r=0;return ReadProcessMemory(hp,(LPCVOID)a,out,8,&r)&&r==8;}
static bool R32(uint64_t a,uint32_t*out){SIZE_T r=0;return ReadProcessMemory(hp,(LPCVOID)a,out,4,&r)&&r==4;}
static int RStr(uint64_t a,char*b,size_t n){SIZE_T r=0;if(!ReadProcessMemory(hp,(LPCVOID)a,b,n,&r))return 0;b[n-1]=0;for(size_t i=0;i<r;i++)if(b[i]==0)return (int)i;return (int)r;}
static uint64_t GA=0;

int main(){
    setbuf(stdout,NULL);
    DWORD pid=FindProc("Pixel Gun 2.exe");
    if(!pid){printf("[!] no juego\n");getchar();return 1;}
    hp=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
    if(!hp){printf("[!] open %u\n",GetLastError());getchar();return 1;}
    // GameAssembly base via toolhelp modules
    HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
    MODULEENTRY32 me; me.dwSize=sizeof(me);
    if(Module32First(s,&me))do{
        if(!_stricmp(me.szModule,"GameAssembly.dll")){ GA=(uint64_t)me.modBaseAddr; break; }
    }while(Module32Next(s,&me));
    CloseHandle(s);
    if(!GA){printf("[!] no GameAssembly\n");getchar();return 1;}
    printf("[*] pid=%u  GameAssembly base=0x%llX\n",pid,(unsigned long long)GA);

    const uint64_t DOMAIN_SLOT=0xC86DF04;   // decoded global holding current domain
    uint64_t slot=GA+DOMAIN_SLOT;
    uint64_t domain=0;
    if(!R64(slot,&domain)){printf("[!] leer slot domain\n");getchar();return 1;}
    printf("[*] domain slot=0x%llX -> domain=0x%llX\n",(unsigned long long)slot,(unsigned long long)domain);
    if(!domain){printf("[!] domain null (no cargado?)\n");getchar();return 1;}

    uint64_t asmb_list=0, asmb_end=0;
    if(!R64(domain+0,&asmb_list)||!R64(domain+8,&asmb_end)){printf("[!] leer assemblies\n");getchar();return 1;}
    if(!asmb_list||asmb_end<asmb_list){printf("[!] assemblies invalidos (%llX / %llX)\n",(unsigned long long)asmb_list,(unsigned long long)asmb_end);getchar();return 1;}
    size_t count=(size_t)((asmb_end-asmb_list)/8);
    printf("[*] assemblies count=%zu\n",count);

    char nb[256];
    for(size_t i=0;i<count && i<400;i++){
        uint64_t asmbl=0,image=0,imgname=0; uint32_t typcnt=0;
        if(!R64(asmb_list+i*8,&asmbl)) continue;
        if(!asmbl) continue;
        if(!R64(asmbl+0,&image)) continue;      // Il2CppAssembly.image @0
        if(!image) continue;
        if(!R64(image+0,&imgname)) continue;    // Il2CppImage.name @0
        int n=RStr(imgname,nb,sizeof(nb));
        R32(image+0x18,&typcnt);                // Il2CppImage.typeCount @0x18
        printf("[IMAGE %3zu] types=%-6u  %s\n",i,typcnt,nb[0]?nb:"(null)");
    }
    printf("[*] listo.\n");
    CloseHandle(hp); getchar(); return 0;
}
