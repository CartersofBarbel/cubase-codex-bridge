#include <windows.h>
#include "model.h"
#include "pipe.h"
#include "panel.h"

namespace {
const char* missingHostFunction(const CuHost* h) {
#define REQUIRED(fn) if(!CU_HOST_HAS_FN(h,fn))return #fn
    REQUIRED(postToUi); REQUIRED(subscribe); REQUIRED(projectDir);
    REQUIRED(trackList); REQUIRED(trackInfo); REQUIRED(trackWatch); REQUIRED(trackName);
    REQUIRED(activeTrack); REQUIRED(insertCount); REQUIRED(insertAt); REQUIRED(insertName);
    REQUIRED(insertActive); REQUIRED(insertBypassed); REQUIRED(paramInfo);
    REQUIRED(paramCount); REQUIRED(paramGet); REQUIRED(paramToString);
#ifdef BRIDGE_CLASSIC
    REQUIRED(service); REQUIRED(resolve); REQUIRED(vtable);
    REQUIRED(skinViewRegister); REQUIRED(skinTemplateExtend);
#endif
#undef REQUIRED
    // Optional edit, QC, undo and automation functions are checked at point of use.
    return nullptr;
}
int fail(const CuHost* h,const char* reason) noexcept {
    h->log(h,CU_LOG_ERROR,"Cubase Bridge not started: %s",reason);
    bridgePipe::stop();
    return 2;
}
}
extern "C" CU_EXPORT int CubaysModMain(const CuHost* h) {
    if(!h || !CU_HOST_HAS_FN(h,log))return 1;
    // cubays-preview exposes a selected track but no project enumeration.
    // The offline canvas has no pipe, workers, tickets or project permissions.
    if(!CU_HOST_HAS_FN(h,trackList) && !CU_HOST_HAS_FN(h,trackWatch) && !CU_HOST_HAS_FN(h,trackInfo))
        return bridgePanel::start(h,true)?0:1;
    if(auto missing=missingHostFunction(h))return fail(h,missing);
    try{
        if(!cbread::prepareAdapter(h))return fail(h,"adapter checks");
        if(!bridgePipe::start(h))return fail(h,"local pipe or worker");
        if(!bridgePipe::subscribe())return fail(h,"event subscription");
        cbread::observeTransport(h);
        if(!bridgePanel::start(h))h->log(h,CU_LOG_WARN,"Bridge panel unavailable. MCP remains active.");
    }catch(...){return fail(h,"initialization exception");}
    h->log(h,CU_LOG_INFO,"Cubase Bridge 2.4.1 ready, local pipe, pid=%lu",GetCurrentProcessId());
    return 0;
}
extern "C" CU_EXPORT void CubaysModExit(){bridgePanel::stop();bridgePipe::stop();}
