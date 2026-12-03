// pg2dct.cpp - clean IL2CPP Dictionary<PlayerRef,PlayerSimulationData> decoder.
// Reads _playerDataLookup entries structurally and extracts each Actor pointer.
// External, read-only, no runtime calls.
// MSVC: cl /O2 /MT /EHsc /LD pg2dct.cpp /Fe:pg2dct.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <math.h>

static HMODULE ga=nullptr;
static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.dct",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}
static bool readn(uintptr_t a, void* out, size_t n){ SIZE_T r=0; return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)a,out,n,&r)&&r==n; }

// get the Simulation from the runner(_instances) like before
static bool get_sim(uintptr_t* outSim, uintptr_t* outRunner){
    typedef void* const* (*fn_dom_asm)(void*,size_t*);
    typedef void* (*fn_asm_img)(void*);
    typedef size_t (*fn_img_cnt)(void*);
    typedef void* (*fn_img_cls)(void*,size_t);
    typedef const char* (*fn_cls_name)(void*);
    typedef const char* (*fn_img_name)(void*);
    typedef void* (*fn_cls_fields)(void*,void**);
    typedef const char* (*fn_field_name)(void*);
    typedef void (*fn_field_static_get)(void*,void*);
    auto dasms=(fn_dom_asm)GetProcAddress(ga,"il2cpp_domain_get_assemblies");
    auto aimg=(fn_asm_img)GetProcAddress(ga,"il2cpp_assembly_get_image");
    auto icnt=(fn_img_cnt)GetProcAddress(ga,"il2cpp_image_get_class_count");
    auto icls=(fn_img_cls)GetProcAddress(ga,"il2cpp_image_get_class");
    auto clsn=(fn_cls_name)GetProcAddress(ga,"il2cpp_class_get_name");
    auto iname=(fn_img_name)GetProcAddress(ga,"il2cpp_image_get_name");
    auto cfl=(fn_cls_fields)GetProcAddress(ga,"il2cpp_class_get_fields");
    auto fnm=(fn_field_name)GetProcAddress(ga,"il2cpp_field_get_name");
    auto fsg=(fn_field_static_get)GetProcAddress(ga,"il2cpp_field_static_get_value");
    if(!dasms||!aimg||!icnt||!icls||!clsn||!iname||!cfl||!fnm||!fsg) return false;
    size_t n=0; void* const* asms=(void* const*)dasms(nullptr,&n);
    void* fusion=nullptr;
    for(size_t a=0;a<n;a++){ void* img=aimg(asms[a]); const char* in=img?iname(img):""; if(in&&strstr(in,"Fusion.Runtime")){fusion=img;break;} }
    if(!fusion) return false;
    void* nr=nullptr; size_t cn=icnt(fusion); if(cn>600000)cn=600000;
    for(size_t i=0;i<cn;i++){ void* c=icls(fusion,i); if(!c)continue; const char* nm=clsn(c); if(nm&&strcmp(nm,"NetworkRunner")==0){nr=c;break;} }
    if(!nr) return false;
    void* instF=nullptr; { void* it=nullptr; void* fld=nullptr; while((fld=cfl(nr,&it))){ const char* nm=fnm(fld); if(nm&&strcmp(nm,"_instances")==0){instF=fld;break;} } }
    if(!instF) return false;
    uintptr_t list=0; fsg(instF,&list);
    uintptr_t items=0; readn(list+0x10,&items,8);
    uintptr_t runner=0; readn(items+0x20,&runner,8);
    uintptr_t sim=0; readn(runner+0x58,&sim,8);
    *outSim=sim; *outRunner=runner; return sim!=0;
}

static DWORD WINAPI Th(LPVOID){
    for(int i=0;i<300&&!ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("no ga\n"); return 1; }
    uintptr_t sim=0,runner=0;
    if(!get_sim(&sim,&runner)){ stg("no sim\n"); return 1; }
    char b[220];
    sprintf_s(b,sizeof(b),"sim=0x%llX runner=0x%llX\n",(unsigned long long)sim,(unsigned long long)runner); stg(b);
    // _playerDataLookup at sim+0x170
    uintptr_t dict=0; readn(sim+0x170,&dict,8);
    sprintf_s(b,sizeof(b),"dict=0x%llX\n",(unsigned long long)dict); stg(b);
    uintptr_t entries=0; readn(dict+0x18,&entries,8);
    int32_t count=0; readn(dict+0x20,&count,4);
    sprintf_s(b,sizeof(b),"dict count=%d entries=0x%llX\n",count,(unsigned long long)entries); stg(b);
    // entries array: element[0] at +0x20 ; Entry{TKey key; PSD value} -> try Actor at several offsets
    // collect clean Actor objects (klass==game entity), dedupe, then scan for world position
    uintptr_t actors[16]; int na=0;
    for(int e=0; e<16 && e<count+8; e++){
        for(int aoff=0x18; aoff<=0x40; aoff+=8){
            uintptr_t act=0;
            if(readn(entries+0x20 + (uintptr_t)e*0x28 + aoff,&act,8) && act>0x1000000000ULL && !(act&7)){
                uint64_t k=0; readn(act,&k,8);
                if(k==0x216B0283568ULL){ // game entity class
                    bool dup=false; for(int q=0;q<na;q++) if(actors[q]==act) dup=true;
                    if(!dup && na<16) actors[na++]=act;
                }
            }
        }
    }
    sprintf_s(b,sizeof(b),"actors=%d\n",na); stg(b);
    for(int q=0; q<na; q++){
        uintptr_t A=actors[q];
        unsigned char ob[0x200]={0}; readn(A,ob,sizeof(ob));
        sprintf_s(b,sizeof(b),"ACTOR[%d] 0x%llX\n",q,(unsigned long long)A); stg(b);
        for(int off=0; off+16<0x200; off+=4){
            float f0,f1,f2; memcpy(&f0,ob+off,4);memcpy(&f1,ob+off+4,4);memcpy(&f2,ob+off+8,4);
            if(f0==f0&&f1==f1&&f2==f2 && fabsf(f0)<500.0f && fabsf(f1)<100.0f && fabsf(f2)<500.0f && f1>-5.0f&&f1<40.0f){
                double mm=sqrt((double)f0*f0+f1*f1+f2*f2);
                if(mm>1.0 && mm<700.0){
                    sprintf_s(b,sizeof(b),"  off+%04X (%.1f, %.1f, %.1f)\n",off,f0,f1,f2); stg(b);
                }
            }
        }
    }
    stg("done\n");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,Th,nullptr,0,nullptr); }
    return TRUE;
}
