// pebytes <file> <rva> <len> : print <len> hex bytes at the section containing RVA
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char**argv){
    if(argc<3){fprintf(stderr,"usage: pebytes file rva [len]\n");return 1;}
    DWORD rva=(DWORD)strtoul(argv[2],0,0);
    size_t len= argc>=4?(size_t)strtoul(argv[3],0,0):64;
    HANDLE f=CreateFileA(argv[1],GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0);
    if(f==INVALID_HANDLE_VALUE){fprintf(stderr,"open fail\n");return 1;}
    DWORD sz=GetFileSize(f,0);
    BYTE* m=(BYTE*)malloc(sz); DWORD rd=0; ReadFile(f,m,sz,&rd,0); CloseHandle(f);
    IMAGE_DOS_HEADER* d=(IMAGE_DOS_HEADER*)m;
    IMAGE_NT_HEADERS* n=(IMAGE_NT_HEADERS*)(m+d->e_lfanew);
    IMAGE_SECTION_HEADER* sc=IMAGE_FIRST_SECTION(n);
    DWORD loff=0; BOOL got=FALSE;
    for(WORD i=0;i<n->FileHeader.NumberOfSections;i++){
        DWORD va=sc[i].VirtualAddress, vs=sc[i].Misc.VirtualSize, ro=sc[i].PointerToRawData, rs=sc[i].SizeOfRawData;
        if(rva>=va && rva<va+vs){ loff=ro+(rva-va); got=TRUE; break; }
    }
    if(!got){fprintf(stderr,"rva %X not in any section\n",rva);free(m);return 1;}
    if(loff+len>sz){len=sz-loff;}
    printf("; RVA %08X -> file %08X, %zu bytes\n",rva,loff,len);
    for(size_t i=0;i<len;i++){
        printf("%02X%s",m[loff+i],((i+1)%16==0)?"\n":" ");
    }
    printf("\n");
    free(m); return 0;
}
