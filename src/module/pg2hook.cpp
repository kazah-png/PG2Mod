// pg2hook.cpp - run il2cpp code on the GAME's render thread via a D3D11 Present hook.
// All IDXGISwapChain instances share one vtable in the process, so we create a dummy
// swapchain, patch vtable slot [8] (Present) to our hook, and inside the hook (running
// on the game's render thread) we execute the il2cpp static-field read. This is the
// architecture that makes il2cpp runtime calls valid (unlike an external thread).
// MSVC: cl /O2 /MT /EHsc /LD pg2hook.cpp /Fe:pg2hook.dll /link d3d11.lib dxgi.lib user32.lib
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"dxgi.lib")

static HMODULE ga=nullptr;
static bool done=false;

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.hook",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

// ---- the real work, only on the game thread ----
static void run_once(void){
    if(done) return;
    done=true;
    stg("HOOK: on game thread (Present). starting il2cpp read.\n");
    for(int i=0;i<200 && !ga;i++){ Sleep(10); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("HOOK: no gameassembly\n"); return; }

    typedef void* const* (*fn_dom_asm)(void*, size_t*);
    typedef void*  (*fn_asm_img)(void*);
    typedef size_t (*fn_img_cnt)(void*);
    typedef void*  (*fn_img_cls)(void*, size_t);
    typedef const char* (*fn_cls_name)(void*);
    typedef void*  (*fn_cls_fields)(void*, void**);
    typedef const char* (*fn_field_name)(void*);
    typedef size_t (*fn_field_off)(void*);
    typedef void   (*fn_field_static_get)(void*, void*);
#define GA(n) GetProcAddress(ga,n)
    auto dasms=(fn_dom_asm)GA("il2cpp_domain_get_assemblies");
    auto aimg =(fn_asm_img)GA("il2cpp_assembly_get_image");
    auto icnt =(fn_img_cnt)GA("il2cpp_image_get_class_count");
    auto icls =(fn_img_cls)GA("il2cpp_image_get_class");
    auto clsn =(fn_cls_name)GA("il2cpp_class_get_name");
    auto cfl  =(fn_cls_fields)GA("il2cpp_class_get_fields");
    auto fnm  =(fn_field_name)GA("il2cpp_field_get_name");
    auto foff =(fn_field_off)GA("il2cpp_field_get_offset");
    auto fsg  =(fn_field_static_get)GA("il2cpp_field_static_get_value");
    if(!dasms||!aimg||!icnt||!icls||!clsn||!cfl||!fnm||!fsg){ stg("HOOK: api missing\n"); return; }

    // find Fusion.Runtime image
    typedef const char* (*fn_img_name)(void*);
    auto iname=(fn_img_name)GA("il2cpp_image_get_name");
    if(!iname){ stg("HOOK: no image name\n"); return; }
    size_t n=0; void* const* asms=dasms(nullptr,&n);
    void* fusion=nullptr;
    for(size_t a=0;a<n;a++){ void* img=aimg(asms[a]); const char* inm=img?iname(img):""; if(inm&&strstr(inm,"Fusion.Runtime")){fusion=img;break;} }
    if(!fusion){ stg("HOOK: no fusion image\n"); return; }

    void* nr=nullptr;
    size_t cn=icnt(fusion); if(cn>600000) cn=600000;
    for(size_t i=0;i<cn;i++){ void* c=icls(fusion,i); if(!c) continue; const char* nm=clsn(c); if(nm&&strcmp(nm,"NetworkRunner")==0){nr=c;break;} }
    if(!nr){ stg("HOOK: no NetworkRunner class\n"); return; }

    // buffered: get runner from _instances, read its _simulation (+0x58) and dump bytes
    static char out[8192]; int oat=0;
    auto emit=[&](const char* s){ size_t l=strlen(s); if(oat+(int)l<(int)sizeof(out)){ memcpy(out+oat,s,l); oat+=(int)l; } };
    char b[220];
    // find _instances static
    void* instF=nullptr; { void* it=nullptr; void* fld=nullptr; while((fld=cfl(nr,&it))){ const char*nm=fnm(fld); if(nm&&strcmp(nm,"_instances")==0){instF=fld;break;} } }
    if(!instF){ emit("no _instances\n"); goto flush_out; }
    uintptr_t value=0; fsg(instF,&value);
    emit("list\n");
    uintptr_t items=0; SIZE_T rd=0;
    ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(value+0x10),&items,sizeof(items),&rd);
    uintptr_t runner=0;
    ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(items+0x20),&runner,sizeof(runner),&rd);
    sprintf_s(b,sizeof(b),"runner=0x%llX\n",(unsigned long long)runner); emit(b);
    // read runner _simulation at +0x58 (and a few object pointers around it)
    uintptr_t sim=0; ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(runner+0x58),&sim,sizeof(sim),&rd);
    sprintf_s(b,sizeof(b),"runner._simulation(+0x58)=0x%llX\n",(unsigned long long)sim); emit(b);
    // dump runner first 0x70 bytes as qwords
    uintptr_t rq[14]; ReadProcessMemory(GetCurrentProcess(),(LPCVOID)runner,rq,sizeof(rq),&rd);
    emit("runner qwords: "); for(int i=0;i<14;i++){ sprintf_s(b,sizeof(b),"[%02d]=0x%llX  ",i*8,(unsigned long long)rq[i]); emit(b); if((i&3)==3)emit("\n"); }
    emit("\n");
    if(sim){
        uintptr_t sq[12]; ReadProcessMemory(GetCurrentProcess(),(LPCVOID)sim,sq,sizeof(sq),&rd);
        sprintf_s(b,sizeof(b),"sim[0x10]=0x%llX sim[0x18]=0x%llX sim[0x20]=0x%llX sim[0x28]=0x%llX\n",
            (unsigned long long)sq[2],(unsigned long long)sq[3],(unsigned long long)sq[4],(unsigned long long)sq[5]); emit(b);
    }
flush_out:
    out[oat]=0;
    HANDLE hf=CreateFileA("C:\\pg2\\.hook",GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf!=INVALID_HANDLE_VALUE){ DWORD w=0; WriteFile(hf,out,(DWORD)oat,&w,0); CloseHandle(hf); }
    return;
#undef GA
}

// ---- present hook ----
typedef HRESULT (STDMETHODCALLTYPE* PresentFn)(IDXGISwapChain*,UINT,UINT);
static PresentFn origPresent=nullptr;
static HRESULT STDMETHODCALLTYPE PresentHook(IDXGISwapChain* sc,UINT sync,UINT flags){
    if(!done) run_once();
    return origPresent(sc,sync,flags);
}

static DWORD WINAPI HookThread(LPVOID){
    stg("pg2hook thread: building device/swapchain to read vtable\n");
    ID3D11Device* dev=nullptr; ID3D11DeviceContext* ctx=nullptr;
    IDXGISwapChain* sc=nullptr;
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount=1; sd.BufferDesc.Width=64; sd.BufferDesc.Height=64;
    sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow=GetDesktopWindow(); sd.SampleDesc.Count=1; sd.Windowed=TRUE;
    D3D_FEATURE_LEVEL fl=(D3D_FEATURE_LEVEL)0;
    HRESULT hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&sd,&sc,&dev,&fl,&ctx);
    if(FAILED(hr)){ stg("no device/swapchain\n"); return 1; }
    // patch vtable[8] = Present
    uintptr_t* vt=*(uintptr_t**)sc;
    origPresent=(PresentFn)vt[8];
    DWORD old=0; VirtualProtect(&vt[8],sizeof(void*),PAGE_READWRITE,&old);
    vt[8]=(uintptr_t)PresentHook;
    VirtualProtect(&vt[8],sizeof(void*),old,&old);
    stg("Present hooked. will dump once on next present.\n");
    // keep dev alive
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,HookThread,nullptr,0,nullptr); }
    return TRUE;
}
