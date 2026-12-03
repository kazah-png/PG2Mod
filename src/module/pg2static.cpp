// pg2static.cpp - FULLY-EXTERNAL static-field reader. Finds NetworkRunner class via
// safe metadata (image/class iteration), locates Il2CppClass::static_fields by
// scanning the class object for a pointer whose +0x20 slot reads as a List<> object,
// then reads the runner list purely by memory. No game-thread, no field_static_get_value.
// MSVC: cl /O2 /MT /EHsc /LD pg2static.cpp /Fe:pg2static.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <math.h>

static HMODULE ga=nullptr;

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.static",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

static bool read8(uintptr_t a, void* out, size_t n){
    SIZE_T r=0;
    return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)a,out,n,&r)&&r==n;
}

// is `obj` a plausible List<T> (vtable ok, int32 size@+0x18 small, items ptr@+0x10)?
static bool like_list(uintptr_t obj){
    if(!obj||obj<0x10000) return false;
    int32_t sz=0; uintptr_t its=0, vt=0;
    if(!read8(obj,&vt,8)) return false;
    if(read8(obj+0x18,&sz,4) && read8(obj+0x10,&its,8)){
        return sz>=0 && sz<4096 && its>0x10000 && !(its&0x7);
    }
    return false;
}

static DWORD WINAPI StaticThread(LPVOID){
    for(int i=0;i<300 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("no gameassembly\n"); return 1; }

    typedef void* const* (*fn_dom_asm)(void*, size_t*);
    typedef void*  (*fn_asm_img)(void*);
    typedef size_t (*fn_img_cnt)(void*);
    typedef void*  (*fn_img_cls)(void*, size_t);
    typedef const char* (*fn_cls_name)(void*);
    typedef const char* (*fn_img_name)(void*);
    auto dasms=(fn_dom_asm)GetProcAddress(ga,"il2cpp_domain_get_assemblies");
    auto aimg =(fn_asm_img)GetProcAddress(ga,"il2cpp_assembly_get_image");
    auto icnt =(fn_img_cnt)GetProcAddress(ga,"il2cpp_image_get_class_count");
    auto icls =(fn_img_cls)GetProcAddress(ga,"il2cpp_image_get_class");
    auto clsn =(fn_cls_name)GetProcAddress(ga,"il2cpp_class_get_name");
    auto iname=(fn_img_name)GetProcAddress(ga,"il2cpp_image_get_name");
    if(!dasms||!aimg||!icnt||!icls||!clsn||!iname){ stg("api missing\n"); return 1; }

    size_t n=0; void* const* asms=(void* const*)dasms(nullptr,&n);
    void* fusion=nullptr;
    for(size_t a=0;a<n;a++){ void* img=aimg(asms[a]); const char* in=img?iname(img):""; if(in&&strstr(in,"Fusion.Runtime")){fusion=img;break;} }
    if(!fusion){ stg("no fusion image\n"); return 1; }

    void* nr=nullptr;
    size_t cn=icnt(fusion); if(cn>600000) cn=600000;
    for(size_t i=0;i<cn;i++){ void* c=icls(fusion,i); if(!c)continue; const char* nm=clsn(c); if(nm&&strcmp(nm,"NetworkRunner")==0){nr=c;break;} }
    if(!nr){ stg("no NetworkRunner class\n"); return 1; }
    stg("NetworkRunner class found\n");

    char b[200];
    // scan the Il2CppClass object for a static_fields pointer: a ptr Q such that
    // *(Q+0x20) [the _instances field] is a List-like object
    uintptr_t sf=0, instVal=0;
    for(int ofs=0; ofs<0x300; ofs+=8){
        uintptr_t Q=0;
        if(!read8((uintptr_t)nr+ofs,&Q,8)) continue;
        if(Q<0x10000 || (Q&7)) continue;
        uintptr_t v=0;
        if(read8(Q+0x20,&v,8)){
            if(like_list(v)){ sf=Q; instVal=v; sprintf_s(b,sizeof(b),"static_fields@class+%X =0x%llX ; _instances list=0x%llX\n",ofs,(unsigned long long)Q,(unsigned long long)v); stg(b); break; }
        }
    }
    if(!sf){ stg("static_fields not auto-located\n"); return 1; }

    // read the _instances List<NetworkRunner>
    int32_t sz=0; uintptr_t items=0;
    read8(instVal+0x18,&sz,4); read8(instVal+0x10,&items,8);
    sprintf_s(b,sizeof(b),"List size=%d items=0x%llX\n",sz,(unsigned long long)items); stg(b);
    uintptr_t runner=0;
    if(read8(items+0x20,&runner,8)){ sprintf_s(b,sizeof(b),"  runner=0x%llX\n",(unsigned long long)runner); stg(b); }
    if(!runner){ stg("no runner\n"); return 1; }

    // runner._simulation at +0x58
    uintptr_t sim=0; read8(runner+0x58,&sim,8);
    sprintf_s(b,sizeof(b),"runner._simulation(+0x58)=0x%llX\n",(unsigned long long)sim); stg(b);
    if(!sim) return 1;

    // dump raw bytes of _players(sim+C0) and _playerDataLookup(sim+170) to ID their layout
    unsigned fields[] = {0xC0,0x170};
    const char* names[] = {"_players","_playerDataLookup"};
    for(int fi=0; fi<2; fi++){
        uintptr_t obj=0;
        read8(sim+fields[fi],&obj,8);
        sprintf_s(b,sizeof(b),"OBJ %s @sim+%03X => 0x%llX\n",names[fi],fields[fi],(unsigned long long)obj); stg(b);
        if(obj<0x10000) continue;
        unsigned char raw[144]={0}; read8(obj,raw,sizeof(raw));
        sprintf_s(b,sizeof(b),"  bytes: "); stg(b);
        for(int k=0;k<144;k++){ sprintf_s(b,sizeof(b),"%02X ",raw[k]); stg(b); if((k&15)==15) stg("\n  "); }
        stg("\n");
        // for _playerDataLookup dict: entries array at +0x18, buckets +0x10
        if(fi==1){
            uintptr_t buckets=0, entries=0;
            memcpy(&buckets,raw+0x10,8); memcpy(&entries,raw+0x18,8);
            sprintf_s(b,sizeof(b),"  dict buckets=0x%llX entries=0x%llX\n",(unsigned long long)buckets,(unsigned long long)entries); stg(b);
            if(entries>0x10000){
                unsigned char eb[0x240]={0}; read8(entries,eb,sizeof(eb));
                // for each heap qword in the entries, follow to an object and look for a
                // Unity Transform: contains a plausible Vector3 local-position triple.
                for(int z=0x0;z<0x240;z+=8){
                    uintptr_t v=0; memcpy(&v,eb+z,8);
                    if(v<0x1000000000ULL || (v&7)) continue;
                    // scan the first 0x100 bytes of the object for a plausible position triple
                    unsigned char ob[0x100]={0}; read8(v,ob,sizeof(ob));
                    for(int off=0; off+16<0x100; off+=8){
                        float f0,f1,f2; memcpy(&f0,ob+off,4); memcpy(&f1,ob+off+4,4); memcpy(&f2,ob+off+8,4);
                        if(f0==f0&&f1==f1&&f2==f2 && f1>-2e3f&&f1<2e3f && f1>-50.0f&&f1<200.0f){
                            // plausible world-ish triple (y in reasonable range)
                            double m=sqrt(f0*f0+f1*f1+f2*f2);
                            if(m>1.0&&m<1e4){
                                sprintf_s(b,sizeof(b),"POS? obj@%03X =0x%llX off=%03X (%.2f, %.2f, %.2f)\n",z,(unsigned long long)v,off,f0,f1,f2); stg(b);
                            }
                        }
                    }
                }
            }
        }
    }
    stg("done\n");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,StaticThread,nullptr,0,nullptr); }
    return TRUE;
}
