#pragma once
#include <cubays/internals.hpp>
#include <cubays/service_internals.h>
#include <cubays/service_plugins.h>

// All host objects and service discovery stay on the UI thread. Public SDK
// operations remain independent if the private adapter cannot be installed.
namespace adapter {
struct Tables {
    const CuInternalsApi* internal{};
    const CuPluginsApi* plugins{};
    void *project{}, *projectVt{}, *rootVt{}, *projectInterfaceVt{};
    void *manager{}, *managerVt{}, *commandsVt{}, *commandVt{};
    const char* reason="not_initialized";
    bool ready=false, timeline=false;
};
inline Tables api{};
inline constexpr int rootOffset=0xf8, projectOffset=0x98, commandOffset=0x20, valueOffset=0x10;
inline constexpr int findCommand=3, runCommand=5, lookupValue=4, valueInt=5;
inline void* eventFactory() noexcept {
    // No DLL is loaded here. The optional service is owned by the host.
    if(!api.timeline)return nullptr;
    auto m=GetModuleHandleW(L"CubaseBridgeProvider.dll");
    using Fn=void*(*)();
    auto fn=m?reinterpret_cast<Fn>(GetProcAddress(m,"BridgeTimelineFactory_v1")):nullptr;
    return fn?fn():nullptr;
}
inline Tables inspect(const CuHost* h) {
    Tables t{};
    if(!h || !h->hostVersion)return t;
    if(strcmp(h->hostVersion,"16.0.5.174")){t.reason="unsupported_build";return t;}
    t.internal=cuGetInternalsApi(h);
    if(!t.internal){t.reason="no_internals_service";return t;}
    if(!CU_SVC_HAS_FN(CuInternalsApi,t.internal,symbolsTrusted)){t.reason="no_trust_check";return t;}
    if(!t.internal->symbolsTrusted()){
        t.reason=CU_SVC_HAS_FN(CuInternalsApi,t.internal,trustNote)?t.internal->trustNote():"untrusted_symbols";
        if(!t.reason || !*t.reason)t.reason="untrusted_symbols";
        return t;
    }
    if(!CU_SVC_HAS_FN(CuInternalsApi,t.internal,vtableSlot) ||
       !CU_SVC_HAS_FN(CuInternalsApi,t.internal,safeCopy)){t.reason="no_slot_checks";return t;}
    t.plugins=cuGetPluginsApi(h);
    if(!CU_HOST_HAS_FN(h,resolve)||!CU_HOST_HAS_FN(h,vtable)){t.reason="no_resolver";return t;}
    t.project=h->resolve("gProject");
    t.manager=h->resolve("gCommandManager");
    t.projectVt=h->vtable(".?AVMProject@Steinberg@@",0);
    t.rootVt=h->vtable(".?AVMRoot@Steinberg@@",0);
    t.projectInterfaceVt=h->vtable(".?AVMRoot@Steinberg@@",projectOffset);
    t.managerVt=h->vtable(".?AVGCommandManager@Steinberg@@",0);
    t.commandsVt=h->vtable(".?AVGCommandManager@Steinberg@@",commandOffset);
    t.commandVt=h->vtable(".?AVGCommand@Steinberg@@",0);
    if(!t.project){t.reason="gProject";return t;}
    if(!t.manager){t.reason="gCommandManager";return t;}
    if(!t.projectVt){t.reason="MProject";return t;}
    if(!t.rootVt || !t.projectInterfaceVt){t.reason="MRoot";return t;}
    if(!t.managerVt || !t.commandsVt){t.reason="GCommandManager";return t;}
    if(!t.commandVt){t.reason="GCommand";return t;}
    t.ready=t.timeline=true;
    t.reason="ok";
    return t;
}
inline void* projectIdentity() noexcept {
    if(!api.ready)return nullptr;
    void* project=nullptr;
    unsigned char* root=nullptr;
    using namespace cubays::native;
    if(!safeRead(api.project,0,project) || safeVtable(project)!=api.projectVt ||
       !safeRead(project,rootOffset,root) || safeVtable(root)!=api.rootVt ||
       safeVtable(root+projectOffset)!=api.projectInterfaceVt)return nullptr;
    return root;
}
inline bool checkedSlot(void* obj,uint32_t slot) noexcept {
    if(!api.ready || !obj)return false;
    void* fn=nullptr;
    return CU_SVC_HAS_FN(CuInternalsApi,api.internal,vtableSlot) && api.internal->vtableSlot(obj,slot,&fn) && fn;
}
}
