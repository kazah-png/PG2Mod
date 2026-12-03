#include <windows.h>
#include <cstdio>
static DWORD WINAPI MarkThread(LPVOID){
    FILE* f=fopen("C:\Users\kzh\pg2mark.txt","w");
    if(f){ fprintf(f,"THREAD\n"); fclose(f); }
    return 0;
}
BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){
        FILE* f=fopen("C:\Users\kzh\pg2mark.txt","w");
        if(f){ fprintf(f,"ATTACH\n"); fclose(f); }
        CreateThread(nullptr,0,MarkThread,nullptr,0,nullptr);
        DisableThreadLibraryCalls(h);
    }
    return TRUE;
}
