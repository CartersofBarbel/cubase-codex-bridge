// CubaysCore.dll entry points, called by the stub (Cubays.dll in Shared Components).
#include <windows.h>
#include "runtime.h"

#include "com.h"
// Local Timeline modification, 2026-12-15. Expose only a borrowed host class factory, if provided on the UI thread.
static Steinberg::FUnknown* service = nullptr;
static DWORD mainThread=0;
extern "C" __declspec(dllexport) Steinberg::FUnknown* LocalTimelineCoreService_v1() {
    return mainThread==GetCurrentThreadId() ? service : nullptr;
}

#include "log.h"

extern "C" __declspec(dllexport) void CubaysCoreStart(Steinberg::FUnknown* hostContext)
{
    const Steinberg::TUID classId=INLINE_UID(0xEEC89683,0x80DB4336,0x9177273E,0x138A763B);
    if(hostContext && hostContext->queryInterface(classId,(void**)&service)==Steinberg::kResultOk)
        mainThread=GetCurrentThreadId();
    try { cucu::runtimeStart(hostContext); }
    catch (...) { CU_LOGE("exception during start"); }
}

extern "C" __declspec(dllexport) void CubaysCoreStop()
{
    try { cucu::runtimeStop(); if(service){service->release();service=nullptr;mainThread=0;} }
    catch (...) {}
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(mod);
        cucu::setSelfModule(mod);
    }
    return TRUE;
}
