struct LiveCurve {
    const CuHost* h=nullptr;
    Plan plan{};
    CuTrack track=nullptr;
    bool watched=false,quick=false,observed=false;
    uint64_t start=0,last=0;
    uint32_t samples=0;
    const char* state="idle";
};
LiveCurve live{};
std::atomic<bool> running{false};
HANDLE clockSignal=nullptr;
S curveState(){
    return "{\"ok\":true,\"state\":"+quote(live.state)+",\"gestures_sent\":"+num(live.samples)+
           ",\"host_write_active_seen\":"+flag(live.observed)+",\"timeline_verified\":false}";
}
void finishCurve(const char* reason) noexcept {
    if(!running.exchange(false))return;
    const auto& h=live.h;
    if(live.quick)h->trackQcEdit(live.track,live.plan.req.slot-1,CU_QC_EDIT_END,0);
    else h->paramEndEdit(live.plan.instance,live.plan.parameter);
    if(live.watched)h->trackWatch(live.track,0);
    live.watched=false; live.state=reason;
}
bool sendValue(double level){
    if(live.quick){
        if(live.h->trackQcEdit(live.track,live.plan.req.slot-1,CU_QC_EDIT_PERFORM,level)<0)return false;
    }else live.h->paramPerformEdit(live.plan.instance,live.plan.parameter,level);
    ++live.samples;return true;
}
double atTime(const Points& points,unsigned n,uint32_t elapsed){
    for(unsigned j=1;j<n;j++){
        auto a=points.p[j-1],b=points.p[j];
        if(elapsed<b.ms) return (a.level+((double)b.level-a.level)*(elapsed-a.ms)/(b.ms-a.ms))/1e9;
    }
    return points.p[n-1].level/1e9;
}
void pumpCurve(){
    auto h=live.h; auto& p=live.plan; auto& r=p.req;
    const uint64_t now=GetTickCount64();
    if(now-live.last>350){finishCurve("stopped_ui_delay");return;}
    char folder[4096]={};int len=h->projectDir(folder,sizeof folder);
    if(!inScope(h,folder,len)){finishCurve("stopped_project_change");return;}
    CuTrackInfo info{};info.structSize=sizeof info;
    if(!h->trackInfo(live.track,&info)||!(info.flags&CU_TRACK_ENABLED) ||
       (CU_HOST_HAS_FN(h,undoInProgress)&&h->undoInProgress())){
        finishCurve("stopped_channel_or_undo");return;
    }
    if(live.quick){
        int32_t w=0;
        if(h->trackQcHeader(live.track,"QCWriteAll",0,&w)<0 || w!=1){finishCurve("stopped_write_off");return;}
        int flags=0;CuTrackQcSlot slots[CU_QC_SLOTS]={};slots[0].structSize=sizeof slots[0];
        if(h->trackQcRead(live.track,slots,CU_QC_SLOTS,&flags)<(int)r.slot ||
           (flags&CU_TRACK_QC_FLAG_LEARNING)){finishCurve("stopped_mapping_change");return;}
        auto& slot=slots[r.slot-1];slot.target[sizeof slot.target-1]=slot.name[sizeof slot.name-1]=0;
        if(!slot.assigned || slot.style!=2 || slot.insert!=p.instance || slot.paramId!=p.parameter ||
           p.label!=slot.name || p.source!=slot.target){finishCurve("stopped_mapping_change");return;}
    }else{
        CuInsertTopbarState bar{};bar.structSize=sizeof bar;
        if(h->insertAt(live.track,r.slot-1)!=p.instance || h->insertTopbarState(p.instance,&bar)!=0 ||
           !bar.writeEnabled || !h->insertActive(p.instance)){finishCurve("stopped_write_off_or_insert_change");return;}
        live.observed|=bar.writeActive!=0;
    }
    auto ms=static_cast<uint32_t>(now-live.start);
    if(!sendValue(atTime(p.pts,r.limit,ms))){finishCurve("stopped_control_error");return;}
    live.last=now;
    if(ms>=p.pts.p[r.limit-1].ms)finishCurve("gesture_completed");
}
S prepareCurve(const CuHost* h,CuTrack t,const Request& r,const std::optional<Plan>& plan,const Points& incoming,ScopedWatch& watch,S out){
    Plan p;p.req=r;p.pts=plan?plan->pts:incoming;
    char nameNow[1024]={};h->trackName(t,nameNow,sizeof nameNow);nameNow[sizeof nameNow-1]=0;p.trackName=nameNow;
    for(unsigned j=0;j<r.limit;j++){
        auto point=p.pts.p[j];
        if(point.level>1000000000u || point.ms>30000 || (!j && point.ms!=0) ||
           (j && point.ms<p.pts.p[j-1].ms+40))return fail("invalid_curve");
    }
    bool qc=r.op==PlanQcCurve,armed=false;
    if(qc){
        if(!CU_HOST_HAS_FN(h,trackQcRead)||!CU_HOST_HAS_FN(h,trackQcEdit)||!CU_HOST_HAS_FN(h,trackQcHeader))return fail("quick_controls_unavailable");
        int f=0;int32_t w=0;
        CuTrackQcSlot slots[CU_QC_SLOTS]={};slots[0].structSize=sizeof slots[0];
        if(h->trackQcRead(t,slots,CU_QC_SLOTS,&f)<(int)r.slot || (f&CU_TRACK_QC_FLAG_LEARNING))return fail("no_qc_or_learning");
        auto& a=slots[r.slot-1];a.target[sizeof a.target-1]=a.name[sizeof a.name-1]=0;
        if(!a.assigned||a.style!=2)return fail("requires_continuous_mapping");
        armed=h->trackQcHeader(t,"QCWriteAll",0,&w)==0 && w==1;
        p.instance=a.insert;p.parameter=a.paramId;p.source=a.target;p.label=a.name;
    }else{
        if(!h->paramBeginEdit||!h->paramPerformEdit||!h->paramEndEdit||!CU_HOST_HAS_FN(h,insertTopbarState))return fail("unsupported_host");
        if(h->insertCount(t)<(int)r.slot)return fail("empty_slot");
        auto i=h->insertAt(t,r.slot-1);CuParamInfo pi{};
        if(!i||!h->insertActive(i)||h->paramCount(i)<=(int)r.offset||h->paramInfo(i,r.offset,&pi)!=0||pi.id!=r.reserved)return fail("parameter_changed");
        double base=0;
        if(CU_HOST_HAS_FN(h,paramRootValue) && h->paramRootValue(i,pi.id,&base)==1)return fail("modulation_active");
        if(pi.stepCount!=0 || !(pi.flags&1) || (pi.flags&(2|16|32768|65536)))return fail("requires_automatable_parameter");
        CuInsertTopbarState bar{};bar.structSize=sizeof bar;
        if(h->insertTopbarState(i,&bar)!=0||!bar.hasAutomation)return fail("automation_unavailable");
        armed=bar.writeEnabled!=0;
        char name[1024]={};h->insertName(i,name,sizeof name);name[sizeof name-1]=0;pi.title[sizeof pi.title-1]=0;
        p.instance=i;p.parameter=pi.id;p.source=name;p.label=pi.title;
    }
    out+=",\"source\":"+quote(p.source.c_str())+",\"parameter\":"+quote(p.label.c_str())+
        ",\"write_enabled\":"+flag(armed)+",\"time_base\":\"milliseconds_from_commit\",\"duration_ms\":"+num(p.pts.p[r.limit-1].ms);
    if(!plan){
        auto id=issue(p,false);
        if(id.empty())return fail("preview_queue_full");
        return out+",\"applied\":false,\"expires_seconds\":120,\"ticket\":"+quote(id.c_str())+"}";
    }
    if(!armed)return fail("write_not_armed");
    if(plan->instance!=p.instance||p.parameter!=plan->parameter||p.source!=plan->source||p.label!=plan->label||p.trackName!=plan->trackName)return fail("stale_preview");
    if(CU_HOST_HAS_FN(h,undoInProgress)&&h->undoInProgress())return fail("undo_busy");
    if(running)return fail("automation_in_progress");
    live=LiveCurve{}; live.h=h;live.plan=p;live.track=t;live.quick=qc;
    if(qc) {
        if(h->trackQcEdit(t,r.slot-1,CU_QC_EDIT_BEGIN,0)!=0)return fail("qc_begin_failed");
    }else h->paramBeginEdit(p.instance,p.parameter);
    live.watched=watch.held;watch.held=false;
    live.state="running";live.last=live.start=GetTickCount64();running=true;
    if(!sendValue(p.pts.p[0].level/1e9)){ finishCurve("stopped_control_error");return fail("control_error"); }
    if(clockSignal)SetEvent(clockSignal);
    return out+",\"gesture_started\":true,\"timeline_verified\":false}";
}
