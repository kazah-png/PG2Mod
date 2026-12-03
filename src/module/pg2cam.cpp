// pg2cam.cpp - PG2 in-process camera probe. Resolves the Unity main camera and
// dumps its world transform position live via IL2CPP runtime_invoke. Proves the
// ESP projection path (camera -> world positions) from inside the process.
// MSVC x64: cl /O2 /MT /EHsc /LD pg2cam.cpp /Fe:pg2cam.dll /link user32.lib
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

static HMODULE ga=nullptr;

static void stg(const char* s){
    HANDLE hf=CreateFileA("C:\\pg2\\.cam",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(hf==INVALID_HANDLE_VALUE) return;
    SetFilePointer(hf,0,0,FILE_BEGIN); SetEndOfFile(hf);
    DWORD w=0; WriteFile(hf,s,(DWORD)strlen(s),&w,0); FlushFileBuffers(hf); CloseHandle(hf);
    CreateFileA("C:\\pg2\\cam.flag",GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(FILE* fl=fopen("C:\\pg2\\cam.flag","w")){ fclose(fl); }
}

typedef void*   (*fn_open_asm)(void*, const char*);
typedef void*   (*fn_cls_img_id)(void*, const char*, const char*);
typedef void*   (*fn_method)(void*, const char*, int);
typedef void*   (*fn_runtime_invoke)(void*, void*, void*, void**);
typedef const void* (*fn_field)(void*, const char*);
typedef void*   (*fn_class_from_name)(void* img, const char* ns, const char* name);

// read a Vector3 (3 floats) from the object's field at `offset` (direct memory)
static void read_vec3(void* obj, unsigned off, float out[3]){
    if(!obj) return;
    float* p = (float*)((char*)obj + off);
    out[0]=p[0]; out[1]=p[1]; out[2]=p[2];
}

static DWORD WINAPI CamThread(LPVOID){
    for(int i=0;i<300 && !ga;i++){ Sleep(50); ga=GetModuleHandleA("GameAssembly.dll"); }
    if(!ga){ stg("no gameassembly"); return 1; }

    auto op=(fn_open_asm)GetProcAddress(ga,"il2cpp_domain_assembly_open");
    auto ci=(fn_cls_img_id)GetProcAddress(ga,"il2cpp_class_from_name");
    auto mt=(fn_method)GetProcAddress(ga,"il2cpp_class_get_method_from_name");
    auto ri=(fn_runtime_invoke)GetProcAddress(ga,"il2cpp_runtime_invoke");
    if(!op||!ci||!mt||!ri){ stg("cam api missing"); return 1; }

    void* core = op(nullptr, "UnityEngine.CoreModule");
    if(!core){ stg("no CoreModule"); return 1; }
    void* camCls = ci(core,"UnityEngine","Camera");
    void* trCls  = ci(core,"UnityEngine","Transform");
    if(!camCls||!trCls){ stg("no Camera/Transform class"); return 1; }

    void* m_getmain = mt(camCls,"get_main",0);
    void* m_gettr  = mt(camCls,"get_transform",0);
    void* m_getpos = mt(trCls,"get_position",0);
    void* m_getrot = mt(trCls,"get_rotation",0);
    if(!m_getmain){ stg("no get_main"); return 1; }

    void* cam = ri(m_getmain, nullptr, nullptr, nullptr);   // Camera.main
    if(!cam){ stg("Camera.main null"); }

    char buf[256];
    for(int loop=1;;loop++){
        cam = ri(m_getmain, nullptr, nullptr, nullptr);
        if(!cam){ stg("cam null"); Sleep(1000); continue; }
        void* tr = m_gettr ? ri(m_gettr, cam, nullptr, nullptr) : nullptr;
        // read position from the camera object's transform field (Unity: m_Pos is
        // part of the Transform's TRS block; we read via get_position if possible)
        // IL2CPP get_position returns a Vector3 by value via output arg on x64.
        struct v3 { float x,y,z; } pos{0,0,0}, rot{0,0,0};
        // get_position is non-static, returns Quaternion for rotation / Vector3 pos.
        void* posOut[1] = { &pos };
        if(m_getpos && tr){ ri(m_getpos, tr, nullptr, posOut); }
        void* rotOut[1] = { &rot };
        if(m_getrot && tr){ ri(m_getrot, tr, nullptr, rotOut); }
        wsprintfA(buf,"frame=%d cam=%p pos=(%.2f, %.2f, %.2f)\n",
                  loop,(void*)cam,pos.x,pos.y,pos.z);
        stg(buf);
        Sleep(500);
        if(loop>400) break;
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD rc, LPVOID){
    if(rc==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h); CreateThread(nullptr,0,CamThread,nullptr,0,nullptr); }
    return TRUE;
}
