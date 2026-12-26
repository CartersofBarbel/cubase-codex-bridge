#pragma once
#include "model.h"
#include <array>

namespace cbread {
// UI thread only. Copies contain no host pointers or project paths.
enum class Activity { Preview, Discard, Applied, Check, Started, Finished, Stopped, Refused };
struct Entry {
    Activity action{};
    std::string time, label, track;
};
struct Panel {
    std::array<Entry,8> recent{};
    int count=0, pending=0, index=0;
    uint64_t lastRequest=0, ticket=0, serial=0;
    bool projectService=false, running=false, curve=false, quick=false, selected=false, autoWrite=false;
    uint32_t slot=0, remaining=0, progress=0, size=0;
    std::array<Point,32> points{};
    std::string track, source, label, before, after;
    double from=0,to=0;
};
Panel snapshot(const CuHost*, int index);
bool permission(const CuHost*);
enum class Decision { Discard, Commit };
bool decide(const CuHost*, uint64_t ticket, Decision);
}

namespace bridgePanel {
bool start(const CuHost*,bool offline=false);
void stop() noexcept;
bool registered() noexcept;
}
