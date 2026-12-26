#include <windows.h>
#include <bcrypt.h>
#include "model.h"
#include "panel.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>
#include <filesystem>
#include <fstream>
#include <array>
#include <optional>
#include <atomic>
#include <cubays/service_project.h>
#ifdef BRIDGE_CLASSIC
#include "cubase/project_api.h"
#else
#include "sdk_mode.h"
#endif

namespace cbread {
#ifdef BRIDGE_TESTING
TestTransport* testTransport=nullptr;
#endif
namespace {
using S = std::string;
// Only the dispatch callback on Cubase's UI thread touches these.
std::unordered_map<CuTrack, uint64_t> ids;
uint64_t serial = 0;
uint64_t token(CuTrack t) {
    if (auto i=ids.find(t); i!=ids.end()) return i->second;
    if (!serial && BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&serial),sizeof(serial),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)
        serial = (GetTickCount64() << 24) ^ GetCurrentProcessId();
    if (++serial == 0) ++serial;
    return ids.emplace(t,serial).first->second;
}
S tid(CuTrack t) {
    char b[24]; snprintf(b,sizeof b,"\"t%016llx\"",(unsigned long long)token(t)); return b;
}
S quote(const char* p) {
    S s="\"";
    static const char hex[]="0123456789abcdef";
    for (auto u=reinterpret_cast<const unsigned char*>(p); *u; ++u) {
        if (*u=='"' || *u=='\\') s+='\\';
        if (*u<0x20) { s+="\\u00"; s+=hex[*u>>4]; s+=hex[*u&15]; }
        else s+=char(*u);
    }
    return s+'"';
}
S number(double d) {
    if (!std::isfinite(d)) return "null";
    char b[48]; auto [end,ec]=std::to_chars(b,b+sizeof b,d,std::chars_format::general,12);
    return ec==std::errc{} ? S(b,end) : S("null");
}
S flag(bool b) {return b?"true":"false";}
S num(int64_t v) {return std::to_string(v);}
S fail(const char* code) { return "{\"ok\":false,\"error\":"+quote(code)+"}"; }
const char* kind(int t) {
    switch(t) {
        case CU_TRACK_AUDIO: return "audio"; case CU_TRACK_INSTRUMENT:return "instrument";
        case CU_TRACK_MIDI: return "midi"; case CU_TRACK_SAMPLER:return "sampler";
        case CU_TRACK_DRUM: return "drum"; case CU_TRACK_GROUP:return "group";
        case CU_TRACK_FX: return "fx"; case CU_TRACK_VCA:return "vca";
        case CU_TRACK_FOLDER:return "folder"; default:return "other";
    }
}
S trackRow(const CuHost* h, CuTrack t, const CuTrackInfo& ti, int pos, CuTrack active) {
    char name[1024]={}; h->trackName(t,name,sizeof name); name[sizeof name-1]=0;
    S s="{\"track_id\":"+tid(t)+",\"position\":"+num(pos)+",\"name\":"+quote(name)+
        ",\"type\":"+quote(kind(ti.type))+",\"selected\":"+flag(ti.flags&CU_TRACK_SELECTED)+
        ",\"active\":"+flag(t==active)+",\"has_channel\":"+flag(ti.flags&CU_TRACK_ENABLED)+
        ",\"has_insert_slots\":"+flag(ti.flags&CU_TRACK_HAS_INSERTS);
    if(ti.flags&CU_TRACK_HAS_COLOR) {
        char color[12]; snprintf(color,sizeof color,"#%06X",(unsigned)(ti.colorArgb&0xffffff));
        s+=",\"color\":"+quote(color);
    }
    return s+"}";
}
struct ScopedWatch {
    const CuHost* host; CuTrack track; bool held=false;
    ~ScopedWatch() { if(held) host->trackWatch(track,0); }
};
S plugin(const CuHost* h, CuInsert i, int slot) {
    char b[1024]={}; h->insertName(i,b,sizeof b); b[sizeof b-1]=0;
    return "{\"slot\":"+num(slot)+",\"name\":"+quote(b)+",\"bypassed\":"+flag(h->insertBypassed(i)!=0)+
        ",\"active\":"+flag(h->insertActive(i)!=0)+"}";
}
void append(S& a, const S& row) { if(!a.empty()) a+=","; a+=row; }
#include "edits.inc"
#ifdef BRIDGE_CLASSIC
#include "cubase/commands.inc"
#include "cubase/transport.inc"
#else
constexpr uint32_t commandCount=18;
S actions(const CuHost*) {return R"({"ok":true,"actions":[],"adapter":"sdk_only"})";}
S action(const CuHost*, const Request&, const std::optional<Plan>&, S, const char*){return fail("sdk_only");}
struct TransportState {bool valid=false,playing=false,recording=false,punch=false,transition=false;};
TransportState transport() noexcept {return {};}
bool canControl(const CuHost*,const TransportState&) {return false;}
bool changePlayback(const CuHost*,bool) noexcept {return false;}
S transportInfo(const TransportState&) {return ",\"transport_known\":false";}
#endif
#include "automation.inc"
#ifdef BRIDGE_CLASSIC
#include "cubase/timeline.inc"
#endif
}
bool prepareAdapter(const CuHost* h){
    adapter::api=adapter::inspect(h);
#ifdef BRIDGE_CLASSIC
    if(!adapter::api.ready){
        h->log(h,CU_LOG_ERROR,"Native adapter refused: %s",adapter::api.reason);
        return false;
    }
#endif
    return true;
}
void observeTransport(const CuHost* h){
#ifdef BRIDGE_CLASSIC
    attachTransport(h);
#else
    (void)h;
#endif
}
void releaseTransport() noexcept {
#ifdef BRIDGE_CLASSIC
    releaseValues(transportValues);
#endif
}
void parametersChanged() noexcept {
    // The event is coalesced across inserts. Check the one the gesture owns.
    // Other preview tickets compare their mapping when redeemed.
    if(running && live.plan.instance && mapping(live.h,live.plan.instance)!=live.plan.identity)
        finishCurve("stopped_mapping_change");
}
void projectChanged() noexcept {stopAutomation(); ids.clear(); edits.clear(); journal={};
#ifdef BRIDGE_CLASSIC
    directIds.clear();
#endif
}
bool isRunning() noexcept {return running.load();}
void setSignal(void* e) noexcept {clockSignal=e;}
void stopAutomation() noexcept {if(running)finishCurve("cancelled");}
void pump() noexcept {
    try { if(running) pumpCurve(); }
    catch(...) {stopAutomation();}
}
bool valid(const Request& r) noexcept {
    if (r.signature!=magic || (r.reserved && r.op!=PlanParam && r.op!=PlanCurve && r.op!=PlanTimeline) || r.offset>1000000) return false;
    switch(r.op) {
        case Status: return !r.track && !r.slot && !r.offset && !r.limit;
        case Tracks: return !r.track && !r.slot && r.limit>=1 && r.limit<=128;
        case Inserts: case QuickControls: return r.track && !r.slot && !r.offset && !r.limit;
        case Parameters: return r.track && r.slot>=1 && r.slot<=256 && r.limit>=1 && r.limit<=32;
        case PlanParam: return r.track && r.slot>=1 && r.slot<=256 && r.limit<=1000000000u;
        case PlanQuick: return r.track && r.slot>=1 && r.slot<=8 && !r.offset && r.limit<=1000000000u;
        case PublishPreview: case Apply: case ApplyCurve: case ApplyManagedCurve: case ApplyAutoWrite: case ApplyTimeline:case TestTimeline:return r.track && !r.slot && !r.limit && !r.offset;
        case TimelineTracks:return !r.track && !r.slot && r.limit>=1&&r.limit<=128;
        case TimelineDetail:return r.track && !r.slot && !r.limit;
        case PlanTimeline:return r.track && r.slot>=1&&r.slot<=7&&r.limit>=1&&r.limit<=(r.slot==7?512u:32u);
        case Actions: return !r.track && !r.slot && !r.offset && !r.limit;
        case PlanAction: return r.slot>=1 && r.slot<=commandCount && r.slot!=5 && (r.slot==1?!r.track:!!r.track) && !r.offset && !r.limit;
        case PlanCurve: return r.track && r.slot>=1 && r.slot<=256 && r.limit>=2 && r.limit<=32;
        case PlanQcCurve: return r.track && r.slot>=1 && r.slot<=8 && !r.offset && r.limit>=2 && r.limit<=32;
        case TimelineStatus: case CurveState: case CurveCancel:return !r.track && !r.offset && !r.slot && !r.limit;
        default:return false;
    }
}
static S execute(const CuHost* h,const Request& input,const Points& pts) {
    if(!valid(input))return fail("invalid_request");
    // Only show a preview after the MCP client checked the expected plug-in.
    if(input.op==PublishPreview){
        auto it=edits.find(input.track);
        if(it==edits.end() || !it->second.serial || it->second.expires<=GetTickCount64())return fail("invalid_or_spent_ticket");
        if(!it->second.published){
            it->second.published=true;
            record(Activity::Preview,it->second);
        }
        return R"({"ok":true})";
    }
    if(input.op==CurveState || input.op==CurveCancel) {
        if(input.op==CurveCancel)stopAutomation();
        return curveState(h);
    }
    const bool managed=input.op==ApplyManagedCurve;
    const bool autoWrite=input.op==ApplyAutoWrite;
    bool applying=input.op==Apply || input.op==ApplyCurve || managed || autoWrite || input.op==ApplyTimeline || input.op==TestTimeline;
    if(applying && running)return fail("automation_in_progress");
    Request r=input;
    std::optional<Plan> plan;
    if(applying){
        auto it=edits.find(input.track);
        if(it==edits.end())return fail("invalid_or_spent_ticket");
        plan=it->second; edits.erase(it);
        if(GetTickCount64()>plan->expires)return fail("ticket_expired");
        r=plan->req;
        if((input.op==ApplyTimeline||input.op==TestTimeline)!=(r.op==PlanTimeline))return fail("wrong_ticket_type");
        if((managed || autoWrite || input.op==ApplyCurve)!=(r.op==PlanCurve || r.op==PlanQcCurve))return fail("wrong_ticket_type");
        if((managed || autoWrite) && r.op!=PlanCurve)return fail("insert_only");
    }
    char folder[4096]={};
    const int pathLen=h->projectDir(folder,sizeof folder);
    const int n=h->trackList(nullptr,0);
    if(n<0 || n>50000) return fail("track_count_unavailable");
    S output="{\"ok\":true,\"listed_count\":"+num(n)+",\"project_dir\":"+
        ((pathLen>0 && pathLen<(int)sizeof folder)?quote(folder):"null");
    const bool editing=(r.op==PlanParam || r.op==PlanQuick);
    const bool curve=r.op==PlanCurve || r.op==PlanQcCurve;
    CuProjectSnapshot file{};
    if((editing || curve || r.op==PlanAction || r.op==Actions) && !inScope(h,folder,pathLen,&file))return fail("copy_only");
    if((editing || curve) && plan && !sameProof(plan->file,file))return fail("stale_preview");
    if(r.op==Actions)return actions(h);
    if(r.op==TimelineStatus){
        if(!inScope(h,folder,pathLen))return fail("copy_only");
        if(!adapter::api.timeline)return fail(adapter::api.reason);
#ifdef BRIDGE_CLASSIC
        return timeline::status(h);
#else
        return fail("sdk_only");
#endif
    }
    if(r.op==TimelineTracks||r.op==TimelineDetail||r.op==PlanTimeline){
        if(!inScope(h,folder,pathLen))return fail("copy_only");
        if(!adapter::api.timeline)return fail(adapter::api.reason);
        if(n==0)return fail("project_loading");
#ifdef BRIDGE_CLASSIC
        return directQuery(h,r,plan,pts,input.op==TestTimeline);
#else
        return fail("sdk_only");
#endif
    }
    if(r.op==PlanAction)return action(h,r,plan,output,folder);
    if (r.op==Status) {
        bool writable=inScope(h,folder,pathLen,&file);
        output+=",\"file_verified\":"+flag(writable && file.revision)+
            ",\"project_service\":"+flag(cuGetProjectApi(h)!=nullptr)+
            ",\"project_activation\":"+num(file.activation)+",\"file_revision\":"+num(file.revision);
        return output+",\"cubase\":"+quote(h->hostVersion?h->hostVersion:"")+
            ",\"cubays_api\":"+num(h->apiVersion)+",\"bridge\":\"2.6.0\",\"read_only\":"+flag(!writable)+",\"quick_controls\":"+
            flag(CU_HOST_HAS_FN(h,trackQcRead))+
            ",\"canvas\":"+flag(bridgePanel::registered())+",\"adapter\":"+quote(adapter::api.reason)+",\"timeline_supported\":"+flag(adapter::api.timeline)+
            ",\"plugin_identity\":"+flag(CU_SVC_HAS_FN(CuPluginsApi,adapter::api.plugins,deviceIdOfInsert))+
            ",\"native_commands\":"+flag(adapter::api.ready)+",\"transport_known\":"+flag(transport().valid)+"}";
    }
    std::vector<CuTrack> tracks(n);
    if(n && h->trackList(tracks.data(),n)!=n) return fail("list_changed");
    CuTrack active=h->activeTrack();
    if(r.op==Tracks) {
        S rows;
        int end=std::min(n,(int)(r.offset+r.limit));
        for(int j=(int)r.offset;j<end;j++) {
            CuTrackInfo ti{}; ti.structSize=sizeof ti;
            if(!tracks[j] || !h->trackInfo(tracks[j],&ti)) return fail("list_changed");
            append(rows,trackRow(h,tracks[j],ti,j+1,active));
        }
        return output+",\"tracks\":["+rows+"],\"next_offset\":"+(end<n?num(end):"null")+"}";
    }
    CuTrack t=nullptr; int pos=0;
    for(auto x:tracks) {
        ++pos; auto it=ids.find(x);
        if(it!=ids.end() && it->second==r.track) { t=x; break; }
    }
    CuTrackInfo info{}; info.structSize=sizeof info;
    if(!t || !h->trackInfo(t,&info)) return fail("track_not_listed_or_stale");
    output+=",\"track\":"+trackRow(h,t,info,pos,active);
    if(r.op!=QuickControls && r.op!=PlanQuick && r.op!=PlanQcCurve && !(info.flags&CU_TRACK_HAS_INSERTS)) {
        if(r.op==Inserts) return output+",\"slot_count\":0,\"inserts\":[]}";
        return fail("no_insert_slots");
    }
    if(!(info.flags&CU_TRACK_ENABLED)) return fail("no_live_channel");
    ScopedWatch watch{h,t};
    if(t!=active || (curve && applying)) {
        if(h->trackWatch(t,1)<=0) return fail("watch_unavailable");
        watch.held=true;
    }
    if(editing || curve) {
        S result=editing?edit(h,t,r,plan,output,file):prepareCurve(h,t,r,plan,pts,watch,output,managed,autoWrite,file);
        if(plan && !result.starts_with("{\"ok\":true"))record(Activity::Refused,*plan);
        return result;
    }
    if(r.op==QuickControls) {
        if(!CU_HOST_HAS_FN(h,trackQcRead))return fail("quick_controls_unavailable");
        CuTrackQcSlot q[CU_QC_SLOTS]={}; q[0].structSize=sizeof(q[0]); int flags=0;
        const int count=h->trackQcRead(t,q,CU_QC_SLOTS,&flags);
        if(count<0 || count>CU_QC_SLOTS)return fail("quick_controls_unavailable");
        S rows;
        for(int k=0;k<count;k++){
            auto& qc=q[k];
            S row="{\"slot\":"+num(k+1)+",\"assigned\":"+flag(qc.assigned!=0);
            if(qc.assigned) {
                qc.name[sizeof qc.name-1]=qc.target[sizeof qc.target-1]=qc.value[sizeof qc.value-1]=0;
                row+=",\"name\":"+quote(qc.name)+",\"target\":"+quote(qc.target)+
                    ",\"display\":"+quote(qc.value)+",\"normalized\":"+number(qc.normalized);
                if(qc.insert) row+=",\"param_id\":"+num(qc.paramId);
            }
            append(rows,row+"}");
        }
        return output+",\"quick_controls\":["+rows+"]}";
    }
    int count=h->insertCount(t);
    if(count<0 || count>256)return fail("slots_unavailable");
    if(r.op==Inserts) {
        S rows;
        for(int j=0;j<count;j++) if(CuInsert i=h->insertAt(t,j))append(rows,plugin(h,i,j+1));
        return output+",\"slot_count\":"+num(count)+",\"inserts\":["+rows+"]}";
    }
    if(r.slot>(unsigned)count) return fail("slot_out_of_range");
    auto i=h->insertAt(t,(int)r.slot-1);
    if(!i)return fail("empty_slot");
    output+=",\"insert\":"+plugin(h,i,r.slot);
    int total=h->paramCount(i);
    if(total<=0)return output+",\"parameter_count\":0,\"parameters\":[],\"next_offset\":null,\"note\":\"No exposed parameters or no live controller\"}";
    const auto identity=mapping(h,i);
    if(identity.generation<0)return fail("parameter_changed");
    const int end=std::min((int)(r.offset+r.limit),total);
    S rows;
    for(int j=(int)r.offset;j<end;j++) {
        CuParamInfo p{};
        if(h->paramInfo(i,j,&p)!=0) {
            append(rows,"{\"index\":"+num(j)+",\"available\":false}");
            continue;
        }
        p.title[sizeof p.title-1]=p.shortTitle[sizeof p.shortTitle-1]=p.units[sizeof p.units-1]=0;
        double value=h->paramGet(i,p.id);
        char display[512]={};
        if(std::isfinite(value)) h->paramToString(i,p.id,value,display,sizeof display);
        display[sizeof display-1]=0;
        S row="{\"index\":"+num(j)+",\"id\":"+num(p.id)+",\"name\":"+quote(p.title)+
            ",\"unit\":"+quote(p.units)+",\"display\":"+quote(display)+",\"normalized\":"+number(value)+
            ",\"default_normalized\":"+number(p.defaultNormalized)+",\"steps\":"+num(p.stepCount)+
            ",\"flags\":"+num(p.flags);
        if(*p.shortTitle && strcmp(p.title,p.shortTitle)) row+=",\"short_name\":"+quote(p.shortTitle);
        append(rows,row+"}");
    }
    if(mapping(h,i)!=identity)return fail("parameter_changed");
    return output+",\"parameter_generation\":"+num(identity.generation)+",\"parameter_count\":"+num(total)+",\"parameters\":["+rows+"],\"next_offset\":"+
        (end<total?num(end):"null")+"}";
}
#include "panel_api.inc"
} // namespace cbread
