// pg2hook9.cpp - stable Present-hook state machine. Each Present does ONE small
// il2cpp step and caches the result, so the render thread is never stalled (fixes
// the flaky crashes). Discovery advances step-by-step toward the NetworkObject list.
// MSVC: cl /O2 /MT /EHsc /LD pg2hook9.cpp /Fe:pg2hook9.dll /link d3d11.lib dxgi.lib user32.lib
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"dxgi.lib")

static HMODULE ga=nullptr;

// API fn pointers cached once
static void* (*d_asms)(void*,size_t*);
static void* (*a_img)(void*);
static size_t (*i_cnt)(void*);
static void* (*i_cls)(void*,size_t);
static const char* (*c_name)(void*);
static const char* (*i_name)(void*);
static void* (*c_fields)(void*,void**);
static const char* (*f_name)(void*);
static size_t (*f_off)(void*);
static void  (*f_static)(void*,void*);

static void* nrClass=nullptr;
static void* instField=nullptr;
static uintptr_t listVal=0, runner=0, sim=0;
static int state=0;

static void logline(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.hook",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_END);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
}

// one small step of discovery, runs on the game thread (Present)
static void step(void){
    char b[160];
    if(!ga) return;
    if(state==0){
        d_asms=(void*(*)(void*,size_t*))GetProcAddress(ga,"il2cpp_domain_get_assemblies");
        a_img =(void*(*)(void*))GetProcAddress(ga,"il2cpp_assembly_get_image");
        i_cnt =(size_t(*)(void*))GetProcAddress(ga,"il2cpp_image_get_class_count");
        i_cls =(void*(*)(void*,size_t))GetProcAddress(ga,"il2cpp_image_get_class");
        c_name=(const char*(*)(void*))GetProcAddress(ga,"il2cpp_class_get_name");
        i_name=(const char*(*)(void*))GetProcAddress(ga,"il2cpp_image_get_name");
        c_fields=(void*(*)(void*,void**))GetProcAddress(ga,"il2cpp_class_get_fields");
        f_name=(const char*(*)(void*))GetProcAddress(ga,"il2cpp_field_get_name");
        f_static=(void(*)(void*,void*))GetProcAddress(ga,"il2cpp_field_static_get_value");
        logline("S0: api ok\n"); state=1; return;
    }
    if(state==1){
        // locate Fusion.Runtime image
        size_t n=0; void* const* asms=(void* const*)d_asms(nullptr,&n);
        void* fusion=nullptr;
        for(size_t a=0;a<n;a++){ void* img=a_img(asms[a]); const char* in=img&&i_name?i_name(img):""; if(in&&strstr(in,"Fusion.Runtime")){fusion=img;break;} }
        if(!fusion){ logline("S1: no fusion image\n"); return; }
        size_t cn=i_cnt(fusion); if(cn>600000) cn=600000;
        for(size_t i=0;i<cn;i++){ void* c=i_cls(fusion,i); if(!c)continue; const char* nm=c_name(c); if(nm&&strcmp(nm,"NetworkRunner")==0){nrClass=c;break;} }
        logline(nrClass?"S1: NetworkRunner class ok\n":"S1: no class\n"); state=2; return;
    }
    if(state==2){
        void* it=nullptr; void* fld=nullptr;
        while((fld=c_fields(nrClass,&it))){ const char* nm=f_name(fld); if(nm&&strcmp(nm,"_instances")==0){instField=fld;break;} }
        logline(instField?"S2: _instances field ok\n":"S2: no _instances\n"); state=3; return;
    }
    if(state==3){
        f_static(instField,&listVal);
        uintptr_t items=0; SIZE_T rd=0;
        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(listVal+0x10),&items,sizeof(items),&rd);
        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(items+0x20),&runner,sizeof(runner),&rd);
        sprintf_s(b,sizeof(b),"S3: runner=0x%llX\n",(unsigned long long)runner); logline(b);
        state=4; return;
    }
    if(state==4){
        SIZE_T rd=0;
        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(runner+0x58),&sim,sizeof(sim),&rd);
        sprintf_s(b,sizeof(b),"S4: runner._simulation(+0x58)=0x%llX\n",(unsigned long long)sim); logline(b);
        state=5; return;
    }
    if(state==5){
        // dump a window of the simulation object as qwords (find object-list pointers)
        uintptr_t sq[24]; SIZE_T rd=0;
        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)sim,sq,sizeof(sq),&rd);
        b[0]=0; int o=0;
        for(int i=0;i<24;i++){ sprintf_s(b+o,sizeof(b)-o,"+0x%02X=0x%llX ",i*8,(unsigned long long)sq[i]); o+=(int)strlen(b+o); if((i&3)==3){ strcat_s(b,"\n"); logline(b); o=0; } }
        state=6; return;
    }
    if(state>=6&&state<7){
        // scan Simulation pointer fields for a List-shaped object (size i32@+0x18, items@+0x10)
        uintptr_t sq[32]; SIZE_T rd=0;
        ReadProcessMemory(GetCurrentProcess(),(LPCVOID)sim,sq,sizeof(sq),&rd);
        char c[180];
        for(int i=0;i<32;i++){
            uintptr_t p=sq[i];
            if(!p||(p&0xFFF)==0xFFF000||p<0x1000) continue;
            int32_t sz=0; uintptr_t its=0; SIZE_T r2=0;
            ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(p+0x18),&sz,sizeof(sz),&r2);
            ReadProcessMemory(GetCurrentProcess(),(LPCVOID)(p+0x10),&its,sizeof(its),&r2);
            if(sz>=0 && sz<4000 && its>0x1000 && !(its&3)){
                sprintf_s(c,sizeof(c),"LIST? +0x%02X ptr=0x%llX size=%d items=0x%llX\n",i*8,(unsigned long long)p,sz,(unsigned long long)its); logline(c);
            }
        }
        state=7; return;
    }
    if(state>=7){ /* done */ }
}

typedef HRESULT (STDMETHODCALLTYPE* PresentFn)(IDXGISwapChain*,UINT,UINT);
static PresentFn origPresent=nullptr;
static HRESULT STDMETHODCALLTYPE PresentHook(IDXGISwapChain* sc,UINT sync,UINT flags){
    if(!ga) ga=GetModuleHandleA("GameAssembly.dll");
    if(ga && state<6) step();
    return origPresent(sc,sync,flags);
}

static DWORD WINAPI HookThread(LPVOID){
    ID3D11Device* dev=nullptr; ID3D11DeviceContext* ctx=nullptr; IDXGISwapChain* sc=nullptr;
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount=1; sd.BufferDesc.Width=64; sd.BufferDesc.Height=64;
    sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow=GetDesktopWindow(); sd.SampleDesc.Count=1; sd.Windowed=TRUE;
    D3D_FEATURE_LEVEL fl=(D3D_FEATURE_LEVEL)0;
    HRESULT hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&sd,&sc,&dev,&fl,&ctx);
    if(FAILED(hr)) return 1;
    uintptr_t* vt=*(uintptr_t**)sc;
    origPresent=(PresentFn)vt[8];
    DWORD old=0; VirtualProtect(&vt[8],sizeof(void*),PAGE_READWRITE,&old);
    vt[8]=(uintptr_t)PresentHook;
    VirtualProtect(&vt[8],sizeof(void*),old,&old);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,HookThread,nullptr,0,nullptr); }
    return TRUE;
}
