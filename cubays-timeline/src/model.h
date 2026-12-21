#pragma once
#include <cubays/cubays.h>
#include <string>
#include <cstdint>
#include <memory>
#include <vector>

// Little-endian. The public surface is an allowlist of fixed-width requests.
// Never pass a CuTrack, CuInsert, path, callback or command to a client.
namespace cbread {
constexpr uint32_t magic = 0x31524243; // CBR1
constexpr uint32_t TestTimeline=21;
constexpr uint32_t ApplyManagedCurve=22;
constexpr uint32_t PublishPreview=23;
constexpr uint32_t ApplyAutoWrite=24; // explicit switch management, no transport
enum Op : uint32_t { Status=1, Tracks, Inserts, Parameters, QuickControls, PlanParam, PlanQuick, Apply, Actions, PlanAction, PlanCurve, PlanQcCurve, CurveState, CurveCancel, ApplyCurve, TimelineStatus, TimelineTracks, TimelineDetail, PlanTimeline, ApplyTimeline };
struct Point {uint32_t ms,level;};
struct Delta {
    uint32_t op,ch,key,value,begin,end,newValue,newBegin,newEnd;
};
static_assert(sizeof(Delta)==36);
struct Points {Point p[32]{};std::shared_ptr<std::vector<Delta>> delta;};
static_assert(sizeof(Points::p)==256);
struct Request {
    uint32_t signature, op;
    uint64_t track;
    uint32_t slot, offset, limit, reserved;
};
static_assert(sizeof(Request)==32);
bool valid(const Request&) noexcept;
std::string query(const CuHost*, const Request&, const Points& pts=Points{});
bool isRunning() noexcept;
void pump() noexcept;
void stopAutomation() noexcept;
void setSignal(void* event) noexcept;
void projectChanged() noexcept;
void parametersChanged() noexcept;
bool prepareAdapter(const CuHost*);
void observeTransport(const CuHost*);
void releaseTransport() noexcept;
#ifdef BRIDGE_TESTING
struct TestTransport {
    bool available=true, playing=false, recording=false, punch=false;
    bool failStart=false, delayed=false, failStop=false, transition=false;
    int starts=0,stops=0;
};
extern TestTransport* testTransport;
#endif
}
