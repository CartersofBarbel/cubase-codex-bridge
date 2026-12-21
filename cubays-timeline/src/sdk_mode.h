#pragma once
#include <cubays/service_plugins.h>
// This build does not include the native adapter. Service lookup is optional.
namespace adapter {
struct Tables {
    const CuPluginsApi* plugins{};
    const char* reason="sdk_only";
    static constexpr bool ready=false, timeline=false;
};
inline Tables api{};
inline Tables inspect(const CuHost* h){return {cuGetPluginsApi(h)};}
inline void* projectIdentity(){return nullptr;}
}
