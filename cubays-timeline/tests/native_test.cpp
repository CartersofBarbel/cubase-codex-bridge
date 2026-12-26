#include <windows.h>
#include <cubays/service_project.h>
#include "../src/model.h"
#include "../src/panel.h"
#include "../src/cubase/touchpoints.h"
#include "../src/score_time.h"
#include <iostream>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <filesystem>
#include <fstream>

struct CuTrack_ { int ref; };
struct CuInsert_ { int ref; };
namespace {
CuTrack_ tracks[2]={{0},{1}};
CuInsert_ effect{1};
int watchCount=0, checks=0;
bool failWatch=false, hideSecond=false;
std::string testFolder;
bool armed=false;
bool reading=false,denyArm=false,busyWriting=false;
bool denyRead=false,requireReadFirst=false,readMissingAtArm=false;
int readEnables=0,writeEnables=0;
int began=0,ended=0,writes=0;
int generation=1;
CuDeviceId device=7;
CuInternalsApi internals{};
CuPluginsApi plugins{};
CuProjectApi project{};
uint64_t revision=1;
int fileResult=CU_PROJECT_OK;
const void* fixtureService(const CuHost*,const char* name,uint32_t version){
    if(version!=1)return nullptr;
    if(!strcmp(name,CU_SVC_PROJECT_NAME) && project.structSize)return &project;
    if(!strcmp(name,CU_SVC_INTERNALS_NAME))return &internals;
    if(!strcmp(name,CU_SVC_PLUGINS_NAME))return &plugins;
    return nullptr;
}
double value=0.25;
void check(bool ok, int line) { ++checks; if(!ok) throw std::runtime_error("check "+std::to_string(checks)+" at line "+std::to_string(line)); }
#define expect(x) check((x),__LINE__)
CuHost fixture() {
    CuHost h{}; h.structSize=sizeof(h); h.apiVersion=CUBAYS_API_VERSION; h.hostVersion="16.test";
    h.trackList=[](CuTrack*out,int cap){ int n=hideSecond?1:2; for(int k=0;out&&k<n&&k<cap;k++)out[k]=&tracks[k];return n;};
    h.projectDir=[](char*b,int cap){return snprintf(b,cap,"D:\\测试");};
    h.activeTrack=[](){return tracks;};
    h.trackInfo=[](CuTrack t,CuTrackInfo*ti){ ti->flags=CU_TRACK_ENABLED|CU_TRACK_HAS_INSERTS|(t->ref?0:CU_TRACK_SELECTED); ti->type=CU_TRACK_AUDIO;return 1;};
    h.trackName=[](CuTrack,char* b,int n){return snprintf(b,n,"重名\"轨\n");};
    h.trackWatch=[](CuTrack t,int on){if(failWatch||!t->ref)return -1; return watchCount+=on?1:-1;};
    h.insertCount=[](CuTrack t){return t->ref&&!watchCount?0:8;};
    h.insertAt=[](CuTrack,int slot)->CuInsert{return slot==2?&effect:nullptr;};
    h.insertName=[](CuInsert,char*b,int n){return snprintf(b,n,"My EQ");};
    h.insertBypassed=[](CuInsert){return 0;};
    h.insertActive=[](CuInsert){return 1;};
    h.paramCount=[](CuInsert){return 35;};
    h.paramInfo=[](CuInsert,int n,CuParamInfo*p){if(!p&&n==CU_PARAM_GENERATION)return generation;p->id=200+n;snprintf(p->title,sizeof p->title,"Gain %d",n);return n==33?-1:0;};
    h.paramGet=[](CuInsert,uint32_t id)->double{return id==234?NAN:0.25;};
    h.paramToString=[](CuInsert,uint32_t,double,char*b,int n){return snprintf(b,n,"-6.0 dB");};
    return h;
}
}
int wmain(int argc, wchar_t** argv) try {
    using namespace cbread;
    auto H=fixture();
    if(argc==2) {
        // Inert SDK fixture for exercising the real DLL and pipe outside Cubase.
        auto module=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        expect(module!=nullptr);
        auto start=reinterpret_cast<CuModMainFn>(GetProcAddress(module,"CubaysModMain"));
        auto stop=reinterpret_cast<CuModExitFn>(GetProcAddress(module,"CubaysModExit"));
        expect(start && stop);
        H.log=[](const CuHost*,CuLogLevel,const char*,...){};
        H.subscribe=[](const CuHost*,CuEventFn,void*){return 1;};
        H.postToUi=[](const CuHost*,void(*fn)(void*),void*ctx){fn(ctx);};
        // Emulate a 1.2.1 service registry on the SDK-only DLL. Every
        // attempt to resolve a private symbol would violate this build.
        H.hostVersion="16.0.10.208";
        H.service=fixtureService;
        plugins.abiVersion=1;plugins.structSize=sizeof plugins;
        plugins.deviceIdOfInsert=[](CuInsert){return device;};
        H.resolve=[](const char*)->void*{std::abort();};
        H.vtable=[](const char*,uint32_t)->void*{std::abort();};
        auto watch=H.trackWatch;
        H.trackWatch=nullptr;
        expect(start(&H)!=0);stop();stop();
        H.trackWatch=watch;
        H.subscribe=[](const CuHost*,CuEventFn,void*){return 0;};
        expect(start(&H)!=0);stop();
        H.subscribe=[](const CuHost*,CuEventFn,void*){return 1;};
        expect(start(&H)==0);stop();stop(); // older API without projectDataGet
        static CuEventFn listener=nullptr;
        static void* cookie=nullptr;
        static int lookups=0;
        H.subscribe=[](const CuHost*,CuEventFn fn,void* user){
            if(!listener){listener=fn;cookie=user;}
            return 1;
        };
        H.projectDataGet=[](const CuHost*,int place,const char* key,char* buf,int cap){
            expect(listener && place==CU_PROJECT_LOCAL && key && !buf && !cap);
            ++lookups;
            return int(CU_PD_NO_PROJECT);
        };
        expect(start(&H)==0 && lookups==1);
        std::cout<<"READY"<<std::endl;
        std::string line;
        while(std::getline(std::cin,line) && line=="file-change"){
            listener(cookie,CU_EVENT_PROJECT_FILE_CHANGED);
            std::cout<<"CHANGED"<<std::endl;
        }
        stop();
        expect(watchCount==0);
        FreeLibrary(module);
        return 0;
    }
    auto request=[&](uint32_t op, uint64_t track=0,uint32_t slot=0,uint32_t off=0,uint32_t limit=0) {
        auto s=query(&H,{magic,op,track,slot,off,limit,0}); expect(watchCount==0);return s;
    };
    expect(!valid({0,Status,0,0,0,0,0})); expect(!valid({magic,100,0,0,0,0,0}));
    expect(!valid({magic,Parameters,1,1,0,33,0})); expect(!valid({magic,Tracks,0,0,0,128,1}));
    expect(request(Status).find("\"listed_count\":2")!=std::string::npos);
    auto a=request(Tracks,0,0,0,1),b=request(Tracks,0,0,1,1);
    expect(a.find("重名\\\"轨\\u000a")!=std::string::npos);expect(a.find("\"next_offset\":1")!=std::string::npos);
    auto id=[](const std::string&s){auto k=s.find("\"track_id\":\"t");return std::stoull(s.substr(k+13,16),nullptr,16);};
    auto t=id(a),u=id(b);expect(t && u && t!=u);
    expect(request(Inserts,t).find("My EQ")!=std::string::npos);
    expect(request(Inserts,u).find("\"slot\":3")!=std::string::npos);
    expect(request(Parameters,u,1,0,8).find("empty_slot")!=std::string::npos);
    expect(request(Parameters,u,90,0,8).find("slot_out_of_range")!=std::string::npos);
    auto s=request(Parameters,u,3,0,4);
    expect(s.find("-6.0 dB")!=std::string::npos);expect(s.find("\"id\":200")!=std::string::npos);
    expect(s.find("\"next_offset\":4")!=std::string::npos);
    auto last=request(Parameters,u,3,32,16);
    expect(last.find("\"available\":false")!=std::string::npos);
    expect(last.find("\"normalized\":null")!=std::string::npos);
    expect(last.find("\"next_offset\":null")!=std::string::npos);
    expect(request(QuickControls,u).find("quick_controls_unavailable")!=std::string::npos);
    failWatch=true;expect(request(Inserts,u).find("watch_unavailable")!=std::string::npos);
    hideSecond=true;expect(request(Inserts,u).find("stale")!=std::string::npos);
    projectChanged();expect(request(Inserts,t).find("stale")!=std::string::npos);
    std::cout<<"Native read-only checks: "<<checks<<" passed\n";
    namespace fs=std::filesystem;
    auto root=fs::temp_directory_path()/("cb-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    expect(fs::create_directory(root));
    auto target=root/"test.cpr";
    auto utf8=[](const fs::path& path){auto x=path.u8string();return std::string(x.begin(),x.end());};
    std::ofstream(target).close();
    auto mod=root/"mods"/"cubays_bridge",settings=root/"settings"/"cubays_bridge";
    fs::create_directories(mod);fs::create_directories(settings);
    std::ofstream(mod/"write-target.txt",std::ios::binary)<<utf8(target);
    testFolder=utf8(root);H.modDir=mod.c_str();
    hideSecond=failWatch=false;
    H.projectDir=[](char*p,int cap){return snprintf(p,cap,"%s",testFolder.c_str());};
    H.paramInfo=[](CuInsert,int n,CuParamInfo*p){if(n==CU_PARAM_GENERATION&&!p)return generation;p->id=200+n;p->flags=1;snprintf(p->title,sizeof p->title,"Gain %d",n);return 0;};
    H.paramGet=[](CuInsert,uint32_t){return value;};
    H.insertTopbarState=[](CuInsert,CuInsertTopbarState* b){b->hasAutomation=1;b->writeEnabled=armed;b->writeActive=armed;return 0;};
    H.paramBeginEdit=[](CuInsert,uint32_t){++began;};
    H.paramPerformEdit=[](CuInsert,uint32_t,double v){value=v;++writes;};
    H.paramEndEdit=[](CuInsert,uint32_t){++ended;};
    H.trackQcHeader=[](CuTrack,const char*,int32_t set,int32_t*w){*w=armed;return set?-1:0;};
    H.trackQcRead=[](CuTrack,CuTrackQcSlot* out,int,int*){out[0].assigned=1;out[0].style=2;out[0].normalized=value;return 1;};
    H.trackQcEdit=[](CuTrack,int,int phase,double v){
        if(phase==CU_QC_EDIT_BEGIN)++began;
        if(phase==CU_QC_EDIT_END)++ended;
        if(phase==CU_QC_EDIT_PERFORM){value=v;++writes;}
        return 0;
    };
    auto ticket=[](const std::string&s,std::string prefix="\"ticket\":\"a"){
        auto k=s.find(prefix);if(k==s.npos)throw std::runtime_error("no fixture ticket: "+s);
        return std::stoull(s.substr(k+prefix.size(),16),nullptr,16);
    };
    expect(request(Status).find("\"read_only\":true")!=std::string::npos);
    std::ofstream(settings/"write-target.txt",std::ios::binary)<<utf8(target);
    auto key=id(request(Tracks,0,0,1,1));
    expect(request(Status).find("\"read_only\":false")!=s.npos);
    // A present service must never degrade to a folder match. A save
    // between preview and commit invalidates both the pipe and canvas ticket.
    H.service=fixtureService;
    project.abiVersion=1;project.structSize=sizeof project;
    expect(request(Status).find("\"read_only\":true")!=s.npos);
    project.snapshot=[](const CuHost*,CuProjectSnapshot*out){
        expect(out && out->structSize==sizeof *out);
        out->activation=7;out->revision=revision;
        return int(CU_PROJECT_OK);
    };
    project.matches=[](const CuHost*,const CuProjectSnapshot*in,const char*file){
        expect(in->activation==7 && in->revision==revision && file && std::string(file)==testFolder+"\\test.cpr");
        return fileResult;
    };
    fileResult=CU_PROJECT_DIFFERENT;
    expect(request(Status).find("\"read_only\":true")!=s.npos);
    fileResult=CU_PROJECT_BUSY;
    expect(request(Status).find("\"read_only\":true")!=s.npos);
    fileResult=CU_PROJECT_OK;
    expect(request(Status).find("\"file_verified\":true")!=s.npos);
    auto beforeSave=ticket(query(&H,{magic,PlanParam,key,3,0,350000000,200}),"\"ticket\":\"e");
    ++revision;
    expect(request(Apply,beforeSave).find("stale_preview")!=s.npos && writes==0);
    H.service=nullptr;project={};
    auto p=ticket(query(&H,{magic,PlanParam,key,3,0,350000000,200}),"\"ticket\":\"e");
    auto applied=request(Apply,p);
    expect(value==0.35 && began==1 && ended==1);
    expect(request(Apply,p).find("spent_ticket")!=s.npos);
    expect(request(Apply,ticket(applied,"\"restore_ticket\":\"e")).find("\"verified\":true")!=s.npos && value==0.25);
    Points pts{};pts.p[0]={0,300000000};pts.p[1]={50,400000000};pts.p[2]={105,500000000};
    auto preview=[&](){return query(&H,{magic,PlanCurve,key,3,0,3,200},pts);};
    auto apply=[&](uint64_t code){return query(&H,{magic,ApplyCurve,code,0,0,0,0});};
    expect(request(Apply,ticket(preview())).find("wrong_ticket_type")!=s.npos);
    expect(apply(ticket(preview())).find("write_not_armed")!=s.npos && began==2);
    armed=true;
    pts.p[1].ms=30;expect(preview().find("invalid_curve")!=s.npos);pts.p[1].ms=50;
    expect(apply(ticket(preview())).find("gesture_started")!=s.npos && isRunning() && value==0.30 && watchCount==1);
    Sleep(50);pump();expect(value>=0.3 && value<=0.5);
    Sleep(85);pump();expect(!isRunning() && value==0.5 && watchCount==0 && began==ended && writes>=4);
    expect(request(CurveState).find("gesture_completed")!=s.npos);
    apply(ticket(preview()));armed=false;pump();expect(!isRunning() && began==ended && watchCount==0);
    expect(request(CurveState).find("stopped_write_off")!=s.npos);
    armed=true;
    auto qc=query(&H,{magic,PlanQcCurve,key,1,0,3,0},pts);
    expect(apply(ticket(qc)).find("gesture_started")!=s.npos && isRunning());
    expect(request(CurveCancel).find("cancelled")!=s.npos && !isRunning() && began==ended);
    armed=false;
    auto managed=[&](){return query(&H,{magic,ApplyManagedCurve,ticket(preview()),0,0,0,0});};
    expect(managed().find("transport_unavailable")!=s.npos && !isRunning());
    expect(request(ApplyManagedCurve,ticket(query(&H,{magic,PlanQcCurve,key,1,0,3,0},pts))).find("insert_only")!=s.npos);
    H.insertTopbarState=[](CuInsert,CuInsertTopbarState* b){
        b->hasAutomation=1;b->writeEnabled=armed;b->readEnabled=reading;b->writeActive=busyWriting;return 0;
    };
    H.setInsertWriteEnabled=[](CuInsert,int on){
        if(on)++writeEnables;
        if(on && requireReadFirst && !reading){readMissingAtArm=true;return;}
        if(denyArm && on)return;
        armed=on!=0;if(on)reading=true;
    };
    H.setInsertReadEnabled=[](CuInsert,int on){
        if(on)++readEnables;
        if(on && denyRead)return;
        reading=on!=0;
    };
    TestTransport tr;testTransport=&tr;
    int beginBefore=began;
    expect(preview().find("\"auto_play_write_available\":true")!=s.npos && !armed && !reading && !tr.playing);
    tr.recording=true;expect(managed().find("record_or_punch_active")!=s.npos);tr.recording=false;
    tr.punch=true;expect(managed().find("record_or_punch_active")!=s.npos);tr.punch=false;
    busyWriting=true;expect(managed().find("already_writing")!=s.npos);busyWriting=false;
    denyArm=true;expect(managed().find("write_enable_failed")!=s.npos);denyArm=false;
    expect(!reading && !armed && tr.starts==0 && !isRunning() && watchCount==0);
    tr.failStart=true;expect(managed().find("playback_refused")!=s.npos);
    expect(!reading && !armed && tr.starts==1 && tr.stops==0 && began==beginBefore);
    tr={};tr.delayed=true;
    expect(managed().find("waiting_for_playback")!=s.npos && isRunning() && reading && armed);
    tr.transition=true;pump();expect(isRunning() && began==beginBefore);
    tr.transition=false;pump();expect(isRunning() && began==beginBefore);
    tr.playing=true;pump();expect(began==beginBefore+1 && ended==beginBefore && value==0.30);
    Sleep(120);pump();
    expect(!isRunning() && !reading && !armed && !tr.playing && tr.stops==1 && value==0.50);
    expect(request(CurveState).find("\"switches_restored\":true")!=s.npos && began==ended);
    tr={};tr.delayed=true;managed();tr.transition=true;stopAutomation();
    expect(!reading && !armed && tr.stops==1 && began==ended && watchCount==0);
    tr={};tr.playing=true;reading=true;
    expect(managed().find("\"gesture_started\":true")!=s.npos && armed);
    stopAutomation();expect(tr.playing && !tr.stops && !tr.starts && reading && !armed);
    tr={};armed=true;managed();pump();stopAutomation();
    expect(!tr.playing && tr.stops==1 && armed && reading);
    tr={};armed=reading=false;managed();pump();tr.playing=false;pump();
    expect(!tr.stops && !reading && !armed && request(CurveState).find("stopped_by_user")!=s.npos);
    tr={};managed();pump();tr.recording=true;pump();
    expect(!tr.stops && !reading && !armed && tr.playing && !isRunning());
    tr={};managed();pump();armed=false;pump();
    expect(!tr.playing && !reading && !armed && !isRunning() && began==ended && watchCount==0);
    tr={};tr.failStop=true;managed();pump();stopAutomation();
    expect(tr.playing && tr.stops==1 && !armed && !reading && !isRunning());
    expect(request(CurveState).find("\"stop_sent\":false")!=s.npos);
    // Exercise both 1.x services and older/truncated host tables, no DAW.
    H.hostVersion="16.0.5.174";
    expect(!adapter::inspect(&H).ready);
    H.service=fixtureService;
    internals.abiVersion=1;internals.structSize=CU_SERVICE_HEADER_SIZE;
    expect(!adapter::inspect(&H).ready);
    internals.structSize=sizeof internals;
    internals.safeCopy=[](const void*,void*,size_t){return 0;};
    internals.vtableSlot=[](const void*,uint32_t,void**){return 0;};
    internals.symbolsTrusted=[](){return 0;};
    H.resolve=[](const char*)->void*{return &tracks[0];};
    H.vtable=[](const char*,uint32_t)->void*{return &tracks[1];};
    expect(!adapter::inspect(&H).ready);
    internals.symbolsTrusted=[](){return 1;};
    plugins.abiVersion=1;plugins.structSize=sizeof plugins;
    plugins.deviceIdOfInsert=[](CuInsert){return device;};
    H.hostVersion="16.0.10.208";
    auto modern=adapter::inspect(&H);
    expect(!modern.ready && !modern.timeline);
    adapter::api=modern;
    expect(request(TimelineStatus).find("unsupported_build")!=s.npos);
    H.hostVersion="16.0.5.174";
    expect(adapter::inspect(&H).timeline);
    H.hostVersion="16.0.10.209";
    expect(!adapter::inspect(&H).ready);
    H.hostVersion="16.0.5.174";
    adapter::api=adapter::inspect(&H);
    H.structSize=offsetof(CuHost,service);
    expect(!adapter::inspect(&H).ready);
    H.structSize=sizeof H;
    auto old=ticket(query(&H,{magic,PlanParam,key,3,0,350000000,200}),"\"ticket\":\"e");
    const auto priorWrites=writes;
    ++generation;
    expect(request(Apply,old).find("stale_preview")!=s.npos && writes==priorWrites);
    auto stale=ticket(preview());++device;
    expect(request(ApplyManagedCurve,stale).find("stale_preview")!=s.npos && !armed);
    tr={};managed();pump();expect(isRunning()&&armed);
    parametersChanged();expect(isRunning());
    ++generation;parametersChanged();
    expect(!isRunning()&&!armed&&!reading&&began==ended&&watchCount==0&&!tr.playing);
    expect(request(CurveState).find("stopped_mapping_change")!=s.npos);
    tr={};managed();pump();++device;pump();
    expect(!isRunning()&&!armed&&!reading&&began==ended&&watchCount==0);
    // SDK-only switch ownership. No transport dependency or transport dispatch.
    tr={}; testTransport=nullptr;
    H.paramRootValue=[](CuInsert,uint32_t,double*){return 0;};
    H.undoInProgress=[](){return 0;};
    requireReadFirst=true;
    auto autoW=[&](){return query(&H,{magic,ApplyAutoWrite,ticket(preview()),0,0,0,0});};
    expect(valid({magic,ApplyAutoWrite,1,0,0,0,0}));
    expect(!valid({magic,ApplyAutoWrite,1,1,0,0,0}));
    expect(preview().find("\"auto_write_available\":true")!=s.npos && !armed && !reading);
    auto changed=ticket(preview());reading=true;
    expect(request(ApplyAutoWrite,changed).find("stale_preview")!=s.npos&&!armed);
    reading=false;
    expect(autoW().find("\"write_changed\":true")!=s.npos && armed && reading && isRunning());
    busyWriting=true;Sleep(130);pump();busyWriting=false;
    expect(!armed&&!reading&&!isRunning()&&began==ended&&watchCount==0);
    expect(request(CurveState).find("gesture_completed")!=s.npos);
    autoW();busyWriting=true;pump();busyWriting=false;
    const int finalWrites=writes;
    pump();expect(!armed&&!reading&&!isRunning()&&writes==finalWrites&&began==ended);
    expect(request(CurveState).find("stopped_write_inactive")!=s.npos);
    expect(request(CurveState).find("\"write_at_loss\":true")!=s.npos);
    expect(request(CurveState).find("\"read_at_loss\":true")!=s.npos);
    autoW();Sleep(130);pump();expect(!armed&&!reading&&began==ended);
    expect(request(CurveState).find("write_activity_missing")!=s.npos);
    expect(request(CurveState).find("\"switches_restored\":true")!=s.npos);
    auto readsBefore=readEnables;
    reading=true;autoW();expect(armed);stopAutomation();expect(!armed&&reading);
    expect(readEnables==readsBefore&&!readMissingAtArm);
    armed=true;autoW();expect(isRunning());stopAutomation();expect(armed&&reading);
    reading=armed=false;
    busyWriting=true;expect(autoW().find("already_writing")!=s.npos&&!armed);busyWriting=false;
    auto armsBefore=writeEnables;
    denyRead=true;expect(autoW().find("read_enable_failed")!=s.npos&&!armed&&!reading&&!isRunning());denyRead=false;
    expect(writeEnables==armsBefore&&watchCount==0);
    denyArm=true;expect(autoW().find("write_enable_failed")!=s.npos&&!armed&&!reading&&!isRunning());denyArm=false;
    expect(request(CurveState).find("\"switches_restored\":true")!=s.npos);
    expect(request(CurveState).find("\"read_prepared\":true")!=s.npos);
    autoW();armed=false;pump();expect(!isRunning()&&!armed&&reading);
    expect(request(CurveState).find("\"switches_restored\":false")!=s.npos);
    reading=false;autoW();++generation;parametersChanged();
    expect(!isRunning()&&!armed&&!reading&&watchCount==0&&began==ended);
    expect(request(ApplyAutoWrite,ticket(query(&H,{magic,PlanQcCurve,key,1,0,3,0},pts))).find("insert_only")!=s.npos);
    H.paramRootValue=nullptr;
    expect(autoW().find("auto_write_unavailable")!=s.npos&&!armed&&!isRunning());
    expect(!tr.starts&&!tr.stops);
    expect(!readMissingAtArm);requireReadFirst=false;
    adapter::api={};H.service=nullptr;
    testTransport=nullptr;armed=true;
    apply(ticket(preview()));projectChanged();expect(!isRunning() && began==ended && watchCount==0);
    // The same ticket can be consumed by either surface, never by both.
    armed=false;reading=false;
    auto panelKey=id(request(Tracks,0,0,1,1));
    auto single=[&](){return ticket(query(&H,{magic,PlanParam,panelKey,3,0,420000000,200}),"\"ticket\":\"e");};
    auto publish=[&](uint64_t x){return request(PublishPreview,x).find("\"ok\":true")!=s.npos;};
    expect(snapshot(&H,0).count==0 && permission(&H));
    uint64_t hidden=single();
    expect(snapshot(&H,0).pending==0 && !decide(&H,hidden,Decision::Commit));
    expect(publish(hidden) && publish(hidden));
    auto card=snapshot(&H,0);
    expect(card.ticket==hidden && !card.selected && !card.curve && card.count==1 && card.to==.42);
    expect(!decide(&H,hidden,Decision::Commit));
    H.activeTrack=[](){return tracks+1;};
    H.insertCount=[](CuTrack){return 8;};
    auto next=single();
    expect(publish(next) && snapshot(&H,1).ticket==hidden);
    expect(decide(&H,next,Decision::Discard));
    expect(request(Apply,next).find("spent_ticket")!=s.npos);
    expect(decide(&H,hidden,Decision::Commit) && value==.42);
    expect(!decide(&H,hidden,Decision::Commit) && snapshot(&H,0).pending==0);
    auto stalePanel=single();expect(publish(stalePanel));
    value=.26;
    expect(!decide(&H,stalePanel,Decision::Commit) && value==.26);
    expect(snapshot(&H,0).recent[0].action==Activity::Refused);
    auto curvePanel=ticket(query(&H,{magic,PlanCurve,panelKey,3,0,3,200},pts));
    expect(publish(curvePanel));
    auto g=snapshot(&H,0);
    expect(g.selected && g.size==3 && g.points[2].ms==105 && g.remaining>0);
    armed=true;
    expect(decide(&H,curvePanel,Decision::Commit) && snapshot(&H,0).running);
    stopAutomation();
    expect(!isRunning() && began==ended && watchCount==0 && snapshot(&H,0).recent[0].action==Activity::Stopped);
    armed=false;
    // Exercise the registered callbacks, including click/release revalidation.
    static CuCanvasClass ui{};
    static int activeWindow=1;
    H.zoneTabRegister=[](const CuHost*,const CuZoneTabDesc* d){
        if(!d || !d->canvas || strcmp(d->id,"cubays_bridge.monitor"))return -1;
        ui=*d->canvas;return 0;
    };
    H.subscribe=[](const CuHost*,CuEventFn,void*){return 1;};
    H.canvasBounds=[](CuCanvas){return CuRect{0,0,1080,340};};
    H.canvasInActiveProject=[](CuCanvas){return activeWindow;};
    H.canvasInvalidate=[](CuCanvas){};
    H.styleColor=[](CuColorRole)->CuColor{return 0xff202020;};
    H.drawFillRect=[](CuCanvas,CuRect,CuColor,float){};
    H.drawCircle=[](CuCanvas,CuPoint,float,CuColor,int,float){};
    H.drawLine=[](CuCanvas,CuPoint,CuPoint,CuColor,float){};
    H.drawText=[](CuCanvas,CuRect,const char*,CuFontRole,CuColor,CuAlign){};
    H.pushClip=[](CuCanvas,CuRect){};H.popClip=[](CuCanvas){};
    expect(bridgePanel::start(&H) && bridgePanel::registered());
    auto paint=[](){ui.paint(nullptr,nullptr);};
    auto click=[](float x,float y){
        CuMouseEvent e{};e.pos={x,y};e.buttons=CU_BUTTON_LEFT;e.kind=CU_MOUSE_DOWN;
        ui.mouse(nullptr,nullptr,&e);e.kind=CU_MOUSE_UP;ui.mouse(nullptr,nullptr,&e);
    };
    const auto originalWrites=writes;
    auto shown=single();expect(publish(shown));paint();
    click(755,297);paint();expect(writes==originalWrites);
    activeWindow=0;click(755,297);expect(writes==originalWrites);
    activeWindow=1;paint();click(755,297);paint();
    auto swapped=single();expect(publish(swapped));paint();click(755,297);
    expect(writes==originalWrites);
    paint();click(755,297);
    expect(writes==originalWrites+1 && value==.42);
    expect(!decide(&H,swapped,Decision::Commit) && decide(&H,shown,Decision::Discard));
    armed=true;
    auto manual=ticket(query(&H,{magic,PlanCurve,panelKey,3,0,3,200},pts));
    expect(publish(manual));paint();click(755,297);paint();click(755,297);
    expect(isRunning());paint();click(1030,22);
    expect(!isRunning() && began==ended && watchCount==0);
    armed=false;
    ui.destroyed(nullptr,nullptr);
    bridgePanel::stop();bridgePanel::stop();paint();expect(!bridgePanel::registered());
    auto previous=single();expect(publish(previous));
    projectChanged();
    expect(!decide(&H,previous,Decision::Commit) && !snapshot(&H,0).count);
    std::ofstream(root/"another.cpr").close();
    expect(request(Status).find("\"read_only\":true")!=s.npos);
    fs::remove(root/"another.cpr");fs::remove(target);fs::remove(mod/"write-target.txt");
    fs::remove(settings/"write-target.txt");fs::remove(mod);fs::remove(settings);
    fs::remove(mod.parent_path());fs::remove(settings.parent_path());fs::remove(root);
    std::cout<<"Native checks with gated writes and automation: "<<checks<<" passed\n";
    timeline::Clock map;
    map.tempo={{0.,120.},{4.,60.}};map.sig={{0.,4,4},{4.,3,4}};
    map.finish(false);expect(map.ticks&&map.bars);
    expect(map.seconds(500,0)==.5);
    expect(map.seconds(480,1)==.5);
    expect(map.seconds((3u<<17)|(1u<<11),2)==4.);
    expect(map.seconds((4u<<17)|(2u<<11)|240,2)==8.5);
    expect(map.secondsAt(map.beatAt(7.25)*480.)==7.25);
    try {map.seconds((4u<<17)|(4u<<11),2);expect(false);}catch(timeline::Failure f){expect(std::string(f.code)=="invalid_bar_beat");}
    timeline::Clock ramp;ramp.tempo={{0.,120.}};ramp.sig={{0.,4,4}};ramp.finish(true);
    expect(!ramp.ticks&&!ramp.bars&&ramp.seconds(1234,0)==1.234);
    expect(!valid({magic,PlanTimeline,5,7,0,513,0}));
    expect(valid({magic,PlanTimeline,5,7,0,512,0}));
    expect(!valid({magic,PlanTimeline,5,3,0,33,0}));
    expect(!valid({magic,ApplyTimeline,0,0,0,0,0}));
    expect(!valid({magic,TestTimeline,2,1,0,0,0}));
    std::cout<<"Native checks including project positions: "<<checks<<" passed\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
