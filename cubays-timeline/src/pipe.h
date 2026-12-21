#pragma once
#include <cubays/cubays.h>
namespace bridgePipe {
bool start(const CuHost*);
bool subscribe();
void stop() noexcept;
}
