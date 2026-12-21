// Optional Cubase service, separate from the Cubays mod. Steinberg MIT
// pluginterfaces only. Its sole job is lending the host class store to the
// verified adapter during a UI callback. No project, files, hooks or threads.
#include <windows.h>
#include <atomic>
#include <new>
#include <cstring>
#include "pluginterfaces/base/ipluginbase.h"

using namespace Steinberg;
namespace {
constexpr TUID serviceId=INLINE_UID(0xDE896D70,0x07F14FD3,0xAD923329,0x71413589);
constexpr TUID classStoreId=INLINE_UID(0xEEC89683,0x80DB4336,0x9177273E,0x138A763B);
thread_local FUnknown* borrowed=nullptr;
bool equal(const char* a,const char* b){return a && b && !memcmp(a,b,sizeof(TUID));}
bool supportedHost(){
    wchar_t path[MAX_PATH]{};
    DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!n||n>=MAX_PATH)return false;
    auto name=wcsrchr(path,L'\\');
    if(!name||_wcsicmp(name+1,L"Cubase 16.exe"))return false;
    DWORD ignored=0;
    auto size=GetFileVersionInfoSizeW(path,&ignored);
    if(!size||size>1024*1024)return false;
    auto buf=HeapAlloc(GetProcessHeap(),0,size);
    if(!buf)return false;
    VS_FIXEDFILEINFO* info=nullptr;
    UINT bytes=0;
    bool ok=GetFileVersionInfoW(path,0,size,buf) &&
        VerQueryValueW(buf,L"\\",reinterpret_cast<void**>(&info),&bytes) && bytes>=sizeof(*info) &&
        info->dwSignature==VS_FFI_SIGNATURE && info->dwFileVersionMS==MAKELONG(0,16) &&
        info->dwFileVersionLS==MAKELONG(174,5);
    HeapFree(GetProcessHeap(),0,buf);
    return ok;
}
class Provider final:public IPluginBase {
    std::atomic<uint32> refs{1};
    FUnknown* store=nullptr;
public:
    tresult PLUGIN_API queryInterface(const TUID iid,void** out) override {
        if(!out)return kInvalidArgument;
        *out=nullptr;
        if(!equal(iid,FUnknown_iid)&&!equal(iid,IPluginBase_iid))return kNoInterface;
        addRef();*out=static_cast<IPluginBase*>(this);return kResultOk;
    }
    uint32 PLUGIN_API addRef() override {return ++refs;}
    uint32 PLUGIN_API release() override {auto n=--refs;if(!n)delete this;return n;}
    tresult PLUGIN_API initialize(FUnknown* context) override {
        if(!context || borrowed || store || !supportedHost())return kResultFalse;
        void* p=nullptr;
        if(context->queryInterface(classStoreId,&p)!=kResultOk||!p)return kResultFalse;
        borrowed=store=static_cast<FUnknown*>(p);return kResultOk;
    }
    tresult PLUGIN_API terminate() override {
        if(store && borrowed!=store)return kResultFalse;
        if(store){auto owned=store;borrowed=store=nullptr;owned->release();}
        return kResultOk;
    }
    ~Provider(){terminate();}
};
class Factory final:public IPluginFactory {
public:
    tresult PLUGIN_API queryInterface(const TUID iid,void** out) override {
        if(!out)return kInvalidArgument;
        *out=nullptr;
        if(!equal(iid,FUnknown_iid)&&!equal(iid,IPluginFactory_iid))return kNoInterface;
        *out=static_cast<IPluginFactory*>(this);return kResultOk;
    }
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* out) override {
        if(!out)return kInvalidArgument;
        *out=PFactoryInfo("CartersofBarbel","https://github.com/CartersofBarbel/cubase-codex-bridge","",
            PFactoryInfo::kUnicode|PFactoryInfo::kComponentNonDiscardable);
        return kResultOk;
    }
    int32 PLUGIN_API countClasses() override {return supportedHost()?1:0;}
    tresult PLUGIN_API getClassInfo(int32 i,PClassInfo* out) override {
        if(!out||i!=0||!supportedHost())return kInvalidArgument;
        *out=PClassInfo(serviceId,1,"Service","Cubase Bridge Timeline Provider");
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString cid,FIDString iid,void** out) override {
        if(!out)return kInvalidArgument;
        *out=nullptr;
        if(!equal(cid,serviceId)||!supportedHost())return kNoInterface;
        auto p=new(std::nothrow) Provider();
        if(!p)return kOutOfMemory;
        auto result=p->queryInterface(iid,out);p->release();return result;
    }
};
Factory factory;
}
extern "C" __declspec(dllexport) bool InitDll(){return true;}
extern "C" __declspec(dllexport) bool ExitDll(){return true;}
extern "C" __declspec(dllexport) IPluginFactory* PLUGIN_API GetPluginFactory(){return &factory;}
extern "C" __declspec(dllexport) FUnknown* BridgeTimelineFactory_v1(){return borrowed;}
