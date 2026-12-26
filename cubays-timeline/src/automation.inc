struct LiveCurve {
    const CuHost* h=nullptr;
    Plan plan{};
    CuTrack track=nullptr;
    bool watched=false,quick=false,observed=false;
    bool autoWrite=false,armedRead=false,preparedRead=false;
    bool managed=false,begun=false,originalRead=false,originalWrite=false;
    bool touchedWrite=false,restored=false,startSent=false,stopSent=false;
    void* project=nullptr;
    uint64_t start=0,last=0,lastActive=0;
    uint64_t maxTickGap=0,lossAt=0;
    bool readAtLoss=false,writeAtLoss=false;
    uint32_t samples=0;
    const char* state="idle";
};
LiveCurve live{};
std::atomic<bool> running{false};
HANDLE clockSignal=nullptr;
S curveState(const CuHost*){
    return "{\"ok\":true,\"state\":"+quote(live.state)+",\"gestures_sent\":"+num(live.samples)+
           transportInfo(transport())+",\"auto_play_write\":"+flag(live.managed)+
           ",\"auto_write\":"+flag(live.autoWrite)+",\"write_changed\":"+flag(live.touchedWrite)+
           ",\"read_prepared\":"+flag(live.preparedRead)+
           ",\"start_sent\":"+flag(live.startSent)+",\"stop_sent\":"+flag(live.stopSent)+
           ",\"switches_restored\":"+((live.managed||live.autoWrite)&&!running?flag(live.restored):"null")+
           ",\"max_tick_gap_ms\":"+num(live.maxTickGap)+
           ",\"inactive_at_ms\":"+(live.lossAt?num(live.lossAt-live.start):"null")+
           ",\"read_at_loss\":"+(live.lossAt?flag(live.readAtLoss):"null")+
           ",\"write_at_loss\":"+(live.lossAt?flag(live.writeAtLoss):"null")+
           ",\"last_write_active_ms\":"+(live.observed?num(live.lastActive-live.start):"null")+
           ",\"host_write_active_seen\":"+flag(live.observed)+",\"timeline_verified\":false}";
}
bool sameProject() noexcept {
#ifdef BRIDGE_TESTING
    if(testTransport)return true;
#endif
    try {return live.project && adapter::projectIdentity()==live.project;}
    catch(...){return false;}
}
// A parameter remap invalidates a gesture, but cleanup can still use the
// original watched device. Never apply switch changes to its replacement.
bool originalDevice() noexcept {
    auto pl=adapter::api.plugins;
    return !live.autoWrite || (live.plan.identity.device &&
        CU_SVC_HAS_FN(CuPluginsApi,pl,deviceIdOfInsert) &&
        pl->deviceIdOfInsert(live.plan.instance)==live.plan.identity.device);
}
bool currentBar(CuInsertTopbarState& bar) noexcept {
    auto h=live.h;
    bar={};bar.structSize=sizeof bar;
    CuTrackInfo info{};info.structSize=sizeof info;
    return h->trackInfo(live.track,&info) &&
           h->insertAt(live.track,live.plan.req.slot-1)==live.plan.instance && originalDevice() &&
           h->insertTopbarState(live.plan.instance,&bar)==0 && bar.hasAutomation;
}
void restoreSwitches() noexcept {
    auto i=live.plan.instance;
    CuInsertTopbarState bar{};
    if(!currentBar(bar))return;
    // Read can succeed while Write is refused. Release our Read change
    // only if there is still no writer and we never acquired Write.
    if(live.preparedRead && !live.begun && !bar.writeEnabled &&
       !bar.writeActive && bar.readEnabled){
        live.h->setInsertReadEnabled(i,0);
        if(!currentBar(bar))return;
    }
    // W may have turned R on. Undo only our own changes, always W first.
    if(live.touchedWrite){
        // A user disarm wins. Never turn Write back on or force Read after it.
        if(live.autoWrite && !bar.writeEnabled){
            live.restored=bool(bar.writeEnabled)==live.originalWrite && bool(bar.readEnabled)==live.originalRead;
            return;
        }
        const bool preserveRead=live.autoWrite && bool(bar.readEnabled)!=live.armedRead;
        if(bar.writeEnabled)live.h->setInsertWriteEnabled(i,0);
        if(!currentBar(bar)||bar.writeEnabled)return;
        if(!preserveRead && bool(bar.readEnabled)!=live.originalRead)live.h->setInsertReadEnabled(i,live.originalRead);
        if(!currentBar(bar))return;
    }
    live.restored=bool(bar.writeEnabled)==live.originalWrite && bool(bar.readEnabled)==live.originalRead;
}
void finishCurve(const char* reason) noexcept {
    if(!running.exchange(false))return;
    const auto& h=live.h;
    const bool same=!live.managed || sameProject();
    if(live.begun && same){
        if(live.quick)h->trackQcEdit(live.track,live.plan.req.slot-1,CU_QC_EDIT_END,0);
        else if(h->insertAt(live.track,live.plan.req.slot-1)==live.plan.instance && originalDevice())
            h->paramEndEdit(live.plan.instance,live.plan.parameter);
    }
    if(live.managed && same){
        auto state=transport();
        if(live.startSent && !state.recording &&
           ((state.valid && state.playing) || (!live.begun && (state.valid || state.transition))))
            live.stopSent=changePlayback(h,false);
        if(sameProject())restoreSwitches();
    }
    if(live.autoWrite)restoreSwitches();
    if(live.watched)h->trackWatch(live.track,0);
    live.watched=false; live.state=reason;
    record(std::strcmp(reason,"gesture_completed")==0?Activity::Finished:Activity::Stopped,live.plan);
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
bool beginGesture(){
    if(live.quick){
        if(live.h->trackQcEdit(live.track,live.plan.req.slot-1,CU_QC_EDIT_BEGIN,0)!=0)return false;
    }else live.h->paramBeginEdit(live.plan.instance,live.plan.parameter);
    live.begun=true;
    live.state="running";live.last=live.start=GetTickCount64();
    return sendValue(live.plan.pts.p[0].level/1e9);
}
void pumpCurve(){
    auto h=live.h; auto& p=live.plan; auto& r=p.req;
    const uint64_t now=GetTickCount64();
    if(live.begun && now>=live.last)live.maxTickGap=std::max(live.maxTickGap,now-live.last);
    if(now-live.last>350){finishCurve("stopped_ui_delay");return;}
    char folder[4096]={};int len=h->projectDir(folder,sizeof folder);
    CuProjectSnapshot active{};
    if(!inScope(h,folder,len,&active) || !sameProof(active,live.plan.file) || (live.managed && !sameProject())){finishCurve("stopped_project_change");return;}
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
        if(live.autoWrite && bool(bar.readEnabled)!=live.armedRead){
            finishCurve("stopped_read_change");return;
        }
        if(live.autoWrite){
            double root=0;
            if(h->paramRootValue(p.instance,p.parameter,&root)!=0){
                finishCurve("stopped_modulation_change");return;
            }
        }
        if(bar.writeActive){
            live.lastActive=now;
            live.observed=true;
        }else if(live.autoWrite && (live.observed || now-live.start>=350)){
            live.lossAt=now;
            live.readAtLoss=bar.readEnabled!=0;live.writeAtLoss=bar.writeEnabled!=0;
            // PerformEdit can still move the plug-in after the host has
            // punched out. Stop instead of reporting a completed take.
            finishCurve(live.observed?"stopped_write_inactive":"write_activity_missing");
            return;
        }
    }
    if(mapping(h,p.instance)!=p.identity){finishCurve("stopped_mapping_change");return;}
    if(live.managed){
        const auto s=transport();
        if((!s.valid && !(s.transition && !live.begun)) || s.recording || s.punch){
            finishCurve("stopped_unsafe_transport");return;
        }
        if(!live.begun){
            live.last=now;
            if(s.valid && s.playing){if(!beginGesture())finishCurve("stopped_control_error");}
            else if(now-live.start>=2000)finishCurve("playback_start_timeout");
            return;
        }
        if(!s.playing){finishCurve("stopped_by_user");return;}
    }
    auto ms=static_cast<uint32_t>(now-live.start);
    if(!sendValue(atTime(p.pts,r.limit,ms))){finishCurve("stopped_control_error");return;}
    live.last=now;
    if(!running || ms<p.pts.p[r.limit-1].ms)return;
    finishCurve(live.autoWrite&&!live.observed?"write_activity_missing":"gesture_completed");
}
S prepareCurve(const CuHost* h,CuTrack t,const Request& r,const std::optional<Plan>& plan,const Points& incoming,ScopedWatch& watch,S out,bool managed,bool autoWrite,const CuProjectSnapshot& file){
    Plan p;p.req=r;p.pts=plan?plan->pts:incoming;
    char nameNow[1024]={};h->trackName(t,nameNow,sizeof nameNow);nameNow[sizeof nameNow-1]=0;p.trackName=nameNow;
    for(unsigned j=0;j<r.limit;j++){
        auto point=p.pts.p[j];
        if(point.level>1000000000u || point.ms>30000 || (!j && point.ms!=0) ||
           (j && point.ms<p.pts.p[j-1].ms+40))return fail("invalid_curve");
    }
    bool qc=r.op==PlanQcCurve,armed=false;
    CuInsertTopbarState bar{};bar.structSize=sizeof bar;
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
        if(!CU_HOST_HAS_FN(h,paramBeginEdit)||!CU_HOST_HAS_FN(h,paramPerformEdit)||!CU_HOST_HAS_FN(h,paramEndEdit)||!CU_HOST_HAS_FN(h,insertTopbarState))return fail("unsupported_host");
        if(h->insertCount(t)<(int)r.slot)return fail("empty_slot");
        auto i=h->insertAt(t,r.slot-1);CuParamInfo pi{};
        if(!i||!h->insertActive(i)||h->paramCount(i)<=(int)r.offset||h->paramInfo(i,r.offset,&pi)!=0||pi.id!=r.reserved)return fail("parameter_changed");
        double base=0;
        const int rootStatus=CU_HOST_HAS_FN(h,paramRootValue)?h->paramRootValue(i,pi.id,&base):-1;
        if(rootStatus==1)return fail("modulation_active");
        if(pi.stepCount!=0 || !(pi.flags&1) || (pi.flags&(2|16|32768|65536)))return fail("requires_automatable_parameter");
        if(h->insertTopbarState(i,&bar)!=0||!bar.hasAutomation)return fail("automation_unavailable");
        armed=bar.writeEnabled!=0;
        p.readBefore=bar.readEnabled!=0;
        p.writeBefore=armed;
        p.canArm=rootStatus==0 && !bar.writeActive && CU_HOST_HAS_FN(h,insertBypassed) && !h->insertBypassed(i) &&
            CU_HOST_HAS_FN(h,setInsertWriteEnabled) && CU_HOST_HAS_FN(h,setInsertReadEnabled) &&
            CU_HOST_HAS_FN(h,undoInProgress);
        auto s=transport();
        out+=transportInfo(s)+",\"read_enabled\":"+flag(bar.readEnabled!=0)+
            ",\"auto_play_write_available\":"+flag(!bar.writeActive && canControl(h,s));
        char name[1024]={};h->insertName(i,name,sizeof name);name[sizeof name-1]=0;pi.title[sizeof pi.title-1]=0;
        p.instance=i;p.parameter=pi.id;p.source=name;p.label=pi.title;
    }
    out+=",\"source\":"+quote(p.source.c_str())+",\"parameter\":"+quote(p.label.c_str())+
        ",\"write_enabled\":"+flag(armed)+",\"time_base\":\"milliseconds_from_gesture_start\",\"duration_ms\":"+num(p.pts.p[r.limit-1].ms);
    p.file=file;
    p.identity=mapping(h,p.instance);
    if(p.identity.generation<0)return fail("parameter_changed");
    p.canArm=p.canArm && p.identity.generation>0 && p.identity.device!=0;
    if(!qc)out+=",\"auto_write_available\":"+flag(p.canArm);
    if(!plan){
        auto id=issue(p,false);
        if(id.empty())return fail("preview_queue_full");
        return out+",\"applied\":false,\"expires_seconds\":120,\"ticket\":"+quote(id.c_str())+"}";
    }
    if(!armed&&!managed&&!autoWrite)return fail("write_not_armed");
    if(autoWrite){
        if(bar.writeActive)return fail("already_writing");
        if(!plan->canArm||!p.canArm)return fail("auto_write_unavailable");
        if(plan->readBefore!=p.readBefore || plan->writeBefore!=armed)return fail("stale_preview");
    }
    if(plan->identity!=p.identity||plan->instance!=p.instance||p.parameter!=plan->parameter||p.source!=plan->source||p.label!=plan->label||p.trackName!=plan->trackName)return fail("stale_preview");
    if(CU_HOST_HAS_FN(h,undoInProgress)&&h->undoInProgress())return fail("undo_busy");
    if(running)return fail("automation_in_progress");
    p.serial=plan->serial;
    live=LiveCurve{}; live.h=h;live.plan=p;live.track=t;live.quick=qc;
    auto s=transport();
    if(managed){
        if(s.recording || s.punch)return fail("record_or_punch_active");
        if(bar.writeActive)return fail("already_writing");
        if(!canControl(h,s))return fail("transport_unavailable");
        auto root=adapter::projectIdentity();
#ifdef BRIDGE_TESTING
        if(!testTransport)
#endif
        if(!root)return fail("no_project");
        live.project=root;
        live.managed=true;live.originalWrite=armed;live.originalRead=bar.readEnabled!=0;
    }
    if(autoWrite){
        if(s.recording || s.punch)return fail("record_or_punch_active");
        live.autoWrite=true;live.originalRead=p.readBefore;live.originalWrite=armed;
        live.armedRead=p.readBefore;
    }
    live.watched=watch.held;watch.held=false;
    live.last=live.start=GetTickCount64();running=true;
    if(managed || autoWrite){
        if(!armed){
            // Read and verify R before requesting W. Do not depend on
            // Cubase implicitly turning on Read inside the Write call.
            if(autoWrite && !bar.readEnabled){
                live.preparedRead=true;
                h->setInsertReadEnabled(p.instance,1);
                if(!running || !currentBar(bar) || !bar.readEnabled || bar.writeEnabled || bar.writeActive){
                    finishCurve("read_enable_failed");return fail("read_enable_failed");
                }
                live.armedRead=true;
                if(mapping(h,p.instance)!=p.identity || h->undoInProgress()){
                    finishCurve("stopped_mapping_change");return fail("stale_preview");
                }
            }
            live.touchedWrite=true;
            h->setInsertWriteEnabled(p.instance,1);
            if(!running || !currentBar(bar) || !bar.writeEnabled || bar.writeActive ||
               (autoWrite && !bar.readEnabled)){
                finishCurve("write_enable_failed");return fail("write_enable_failed");
            }
        }
        live.armedRead=bar.readEnabled!=0;
    }
    if(managed){
        auto now=transport();
        if(!now.valid || now.playing!=s.playing || now.recording || now.punch || !sameProject()){
            finishCurve("transport_changed");return fail("transport_changed");
        }
        if(!s.playing){
            live.state="waiting_for_playback";
            live.startSent=changePlayback(h,true);
            if(!live.startSent){finishCurve("playback_refused");return fail("playback_refused");}
        }
    }
    if(!running || mapping(h,p.instance)!=p.identity){
        finishCurve("stopped_mapping_change");return fail("stale_preview");
    }
    if(!live.startSent && !beginGesture()){finishCurve("stopped_control_error");return fail("control_error");}
    record(Activity::Started,p);
    if(clockSignal)SetEvent(clockSignal);
    return out+",\"auto_play_write\":"+flag(managed)+",\"auto_write\":"+flag(autoWrite)+
        ",\"write_changed\":"+flag(live.touchedWrite)+",\"start_sent\":"+flag(live.startSent)+
        ",\"gesture_started\":"+flag(live.begun)+",\"state\":"+quote(live.state)+",\"timeline_verified\":false}";
}
