// Visual fixture only. Build target bridge-scene is excluded from all packages.
// No pipe, project access, native adapter or parameter writes.
#include "../src/panel.h"
namespace cbread {
bool isRunning() noexcept {return false;}
void stopAutomation() noexcept {}
bool permission(const CuHost*) {return false;}
bool decide(const CuHost*,uint64_t,Decision){return false;}
Panel snapshot(const CuHost*,int) {
    Panel p;
    p.serial=p.ticket=p.pending=1;p.selected=p.curve=true;p.remaining=96;
    p.label="Mid Gain";p.source="Studio EQ";p.track="Electric Piano";p.slot=1;
    p.size=6;
    p.points={Point{0,240000000},Point{650,240000000},Point{1450,660000000},
              Point{2200,770000000},Point{3000,410000000},Point{4000,410000000}};
    p.recent[0]={Activity::Preview,"10:24:38","Mid Gain",p.track};
    p.recent[1]={Activity::Applied,"10:23:02","Low Shelf",p.track};
    p.recent[2]={Activity::Discard,"10:22:10","Feedback","Stereo Delay"};
    p.recent[3]={Activity::Finished,"10:20:46","Mix","Room Reverb"};
    p.count=4;
    return p;
}
}
extern "C" CU_EXPORT int CubaysModMain(const CuHost* h){return bridgePanel::start(h,true)?0:1;}
extern "C" CU_EXPORT void CubaysModExit(){bridgePanel::stop();}
