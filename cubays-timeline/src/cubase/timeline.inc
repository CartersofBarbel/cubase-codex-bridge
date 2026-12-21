// Native timeline. Nothing in the public response carries a note, pitch, timestamp stream,
// host address, callback, or arbitrary command. Indices are one-based within the live track.
using namespace timeline;
std::unordered_map<PO*,uint64_t> directIds;
uint64_t directId(PO* t){
    auto i=directIds.find(t);if(i!=directIds.end())return i->second;
    uint64_t id=0;
    need(BCryptGenRandom(nullptr,(PUCHAR)&id,sizeof id,BCRYPT_USE_SYSTEM_PREFERRED_RNG)==0&&id,"no_id");
    directIds[t]=id;return id;
}
S projectId(PO* t){char b[22]{};snprintf(b,sizeof b,"\"l%016llx\"",(unsigned long long)directId(t));return b;}
struct Digest {
    uint64_t v=14695981039346656037ull;
    template<class T>void put(T val){
        auto p=reinterpret_cast<const unsigned char*>(&val);
        for(size_t j=0;j<sizeof val;++j){v^=p[j];v*=1099511628211ull;}
    }
    void name(const S& s){put(s.size());for(char c:s)put(c);}
};
void timeKey(Digest& d,const Clock& m){
    d.put(m.ticks);d.put(m.bars);
    for(auto& e:m.tempo){d.put(e.seconds);d.put(e.bpm);}
    for(auto& z:m.sig){d.put(z.seconds);d.put(z.top);d.put(z.bottom);}
}
PO* resolveTrack(const CuHost* h,const std::vector<PO*>& all,uint64_t id){
    for(auto t:all){auto i=directIds.find(t);if(i!=directIds.end()&&i->second==id)return t;}
    int n=h->trackList(nullptr,0);need(n>0&&n<50000,"project_loading");
    std::vector<CuTrack> cb(n);need(h->trackList(cb.data(),n)==n,"list_changed");
    for(auto c:cb){
        auto i=ids.find(c);if(i==ids.end()||i->second!=id)continue;
        char name[1024]={};h->trackName(c,name,sizeof name);name[1023]=0;
        need(name[0],"use_timeline_id");
        PO* found=nullptr;
        for(auto t:all)if(trackLabel(t)==name){need(!found,"use_timeline_id");found=t;}
        need(found,"use_timeline_id");return found;
    }
    throw Failure{"track_not_listed_or_stale"};
}
struct Part{ PO* obj;double a,b; };
std::vector<Part> partsOf(Root r,PO* track){
    std::vector<Part> result;
    if(!hasMidi(track))return result;
    auto ctx=context(r,track);need(!!ctx,"missing_track_context");
    for(auto p:children(track))if(dynamic_cast<MMidiPartEvent*>(p)){
        auto a=start(p,ctx),b=end(p,ctx);need(std::isfinite(a)&&std::isfinite(b),"part_time");
        result.push_back({p,a,b});
    }
    std::stable_sort(result.begin(),result.end(),[](auto& x,auto& y){return x.a<y.a;});
    return result;
}
struct Cell { PO* obj=nullptr; double t=0,value=0; };
std::vector<Cell> cells(Root r,PO* l){
    std::vector<Cell> out;
    if(!l)return out;
    auto ctx=context(r,l);need(ctx,"missing_lane_context");
    for(auto p:children(l)){
        auto cp=dynamic_cast<ICurvePoint*>(p);
        need(cp,"unknown_curve_event");
        double time=start(p,ctx),val=method<7,double>(cp);
        need(std::isfinite(time)&&normalized(val),"invalid_curve_event");
        out.push_back({p,time,val});
    }
    std::stable_sort(out.begin(),out.end(),[](auto& x,auto& y){return x.t<y.t;});
    return out;
}
bool sameCells(const std::vector<Cell>& x,const std::vector<Cell>& y){
    if(x.size()!=y.size())return false;
    for(size_t i=0;i<x.size();++i)if(!sameTime(x[i].t,y[i].t)||std::abs(x[i].value-y[i].value)>0.000002)return false;
    return true;
}
struct Transaction {
    Root root;
    Handle edit;
    explicit Transaction(Root rr):root(rr),edit(create(rr.host,editId)){need(!!edit.p,"no_edit_factory");}
    void insert(U* ctx,U* obj){need(ctx&&obj&&method<5,int>(edit.p,ctx,obj)==0,"insert_refused");}
    void remove(U* ctx,PO* obj){need(ctx&&obj&&method<6,int>(edit.p,ctx,obj)==0,"remove_refused");}
    void commit(const char* label){method<4,void>(edit.p,root.project,label);}
};
struct Group {
    const CuHost* h;
    bool open=false;
    explicit Group(const CuHost* h0):h(h0){
        need(CU_HOST_HAS_FN(h,undoGroupAbort)&&CU_HOST_HAS_FN(h,undoGroupBegin)&&CU_HOST_HAS_FN(h,undoGroupEnd),"no_undo_support");
        need(!CU_HOST_HAS_FN(h,undoInProgress)||!h->undoInProgress(),"undo_busy");
        need(!running,"automation_in_progress");
        need(h->undoGroupBegin(h)==0,"history_busy");open=true;
    }
    void finish(bool rollback,const char* label){
        open=false;
        if(rollback)need(h->undoGroupAbort(h,1)==0,"undo_check_required");
        else need(h->undoGroupEnd(h,label)==0,"history_check_required");
    }
    ~Group(){if(open)h->undoGroupAbort(h,1);}
};
struct Input {
    const CuHost* h;Root root;PO* track;Clock clock;Request req;Points pts;const Plan* saved;
    bool test=false;Digest d{};
    S issueOrCheck(S fields){
        need(!saved,"internal_request");
        Plan p;p.req=req;p.pts=pts;p.digest=d.v;
        auto ticket=issue(p,false);need(!ticket.empty(),"preview_queue_full");
        return fields+",\"ticket\":"+quote(ticket.c_str())+",\"applied\":false,\"expires_seconds\":120}";
    }
    void ready(){
        need(root.host,"timeline_provider_inactive");
        need(saved&&saved->digest==d.v,"stale_preview");
    }
    S result(S fields,bool verified,bool reverted){
        if(!verified||!reverted)return fail(!reverted?"undo_check_required":"readback_failed_rolled_back");
        return fields+",\"verified\":true,\"applied\":"+flag(!test)+",\"rolled_back\":"+flag(test)+",\"saved_to_disk\":false}";
    }
};
const char* paramName(int k){return k==0?"volume":k==1?"pan":"mute";}
S prepareLane(Input& in,S fields){
    auto r=in.req;Root root=in.root;int k=int(r.slot)-1;bool replace=r.reserved==1;
    need(r.limit>=2&&r.limit<=32&&r.offset<=2&&r.reserved<=1,"invalid_curve");
    need(hasAudioChannel(in.track),"requires_mixer_channel");
    U* a=automation(in.track);need(a,"automation_unavailable");
    PO* l=lane(a,k);auto old=cells(root,l);auto& d=in.d;
    d.put(l);
    for(auto& c:old){d.put(c.obj);d.put(c.t);d.put(c.value);}
    std::vector<Cell> add,expected;
    for(unsigned j=0;j<r.limit;++j){
        auto p=in.pts.p[j];
        double when=in.clock.seconds(p.ms,r.offset);
        need(when>=0.&&when<=86400.&&(add.empty()||when-add.back().t>=0.001-1e-8),"invalid_time_order");
        need(p.level<=1000000000u&&(k!=2||p.level==0||p.level==1000000000u),"bad_value");
        add.push_back({nullptr,when,p.level/1e9});
    }
    std::vector<PO*> removed;
    for(auto& c:old){
        if(replace&&c.t>=add.front().t-timeTolerance&&c.t<=add.back().t+timeTolerance)removed.push_back(c.obj);
        else{
            for(auto& v:add)need(!sameTime(v.t,c.t),"point_already_exists");
            expected.push_back(c);
        }
    }
    need(removed.size()<=2048,"too_many_points");
    expected.insert(expected.end(),add.begin(),add.end());
    std::sort(expected.begin(),expected.end(),[](auto& m,auto& n){return m.t<n.t;});
    need(!sameCells(old,expected),"no_change");
    fields+=",\"lane\":"+quote(paramName(k))+",\"points_before\":"+num(old.size())+",\"points_to_insert\":"+num(add.size())+
        ",\"points_to_replace\":"+num(removed.size())+",\"new_lane\":"+flag(!l)+",\"first_point_after_zero_on_empty_lane\":"+flag(old.empty()&&add.front().t>0.)+
        ",\"from_project_seconds\":"+number(add.front().t)+",\"to_project_seconds\":"+number(add.back().t)+",\"read_switch_unchanged\":true";
    if(!in.saved)return in.issueOrCheck(fields);
    in.ready();
    need(!in.test||l,"new_lane_requires_commit");
    constexpr auto label="Local Timeline - track automation";
    Group group(in.h);
    if(!l)l=lane(a,k,true);
    need(l,"cannot_create_lane");
    U* ctx=context(root,l);need(ctx,"missing_lane_context");
    Transaction tr(root);
    for(auto p:removed)tr.remove(ctx,p);
    for(auto& c:add){
        U* obj=create(root.host,pointId);need(obj,"cannot_create_point");
        auto po=as<PO>(obj,objectId);
        auto cp=dynamic_cast<ICurvePoint*>(po);
        need(po&&cp,"point_interface");
        method<21,int>(po,ctx,c.t,(U*)nullptr);
        method<8,void>(cp,c.value);
        tr.insert(ctx,obj);
    }
    tr.commit(label);
    bool verified=sameCells(expected,cells(root,lane(a,k)));
    bool rollback=in.test||!verified;
    group.finish(rollback,label);
    bool reverted=!rollback||sameCells(old,cells(root,lane(a,k)));
    return in.result(fields,verified,reverted);
}

#include "midi.inc"
S directImpl(const CuHost* h,const Request& req,const Plan* saved,const Points& pts,bool test){
    Root root=rootFor(h);
    need(root.stage==5,"timeline_unavailable");
    if(req.op==PlanTimeline)need(root.host,"timeline_provider_inactive");
    std::vector<PO*> all;collect(root.po,all);
    if(req.op==TimelineTracks){
        S rows;
        unsigned last=(unsigned)std::min(all.size(),size_t(req.offset+req.limit));
        for(unsigned j=req.offset;j<last;++j){
            auto t=all[j];bool midi=hasMidi(t);
            S row="{\"timeline_id\":"+projectId(t)+",\"position\":"+num(j+1)+",\"name\":"+quote(trackLabel(t).c_str())+
                ",\"midi\":"+flag(midi)+",\"mixer\":"+flag(hasAudioChannel(t))+",\"folder\":"+flag(dynamic_cast<MFolderTrack*>(t)!=nullptr);
            if(midi)row+=",\"parts\":"+num(partsOf(root,t).size());
            append(rows,row+"}");
        }
        return "{\"ok\":true,\"tracks\":["+rows+"],\"next_offset\":"+(last<all.size()?num(last):"null")+"}";
    }
    auto t=resolveTrack(h,all,req.track);
    Clock clock=projectClock(root);
    S fields="{\"ok\":true,\"timeline_id\":"+projectId(t)+",\"track\":"+quote(trackLabel(t).c_str())+
          ",\"provider_ready\":"+flag(root.host)+",\"musical_ticks\":"+flag(clock.ticks)+",\"bars\":"+flag(clock.bars)+",\"ppq\":480";
    if(req.op==TimelineDetail){
        auto parts=partsOf(root,t);
        S ps,lanes;
        int count=0;
        for(auto& p:parts){
            ++count;
            if(req.offset&&req.offset!=unsigned(count))continue;
            int notes=0,cc=0,sel=0;
            for(auto o:children(p.obj)){
                if(dynamic_cast<MMidiNote*>(o)){
                    ++notes;if(method<12,unsigned char>(o))++sel;
                }
                if(dynamic_cast<MMidiController*>(o))++cc;
            }
            if(ps.size()<32000)append(ps,"{\"part_no\":"+num(count)+",\"notes\":"+num(notes)+",\"cc\":"+num(cc)+
                ",\"selected_notes\":"+num(sel)+",\"selected_part\":"+flag(method<12,unsigned char>(p.obj)!=0)+"}");
        }
        need(req.offset==0||req.offset<=parts.size(),"part_not_found");
        if(hasAudioChannel(t))if(auto a=automation(t))for(int k=0;k<3;k++){
            auto l=lane(a,k); auto events=cells(root,l);
            append(lanes,"{\"lane\":"+quote(paramName(k))+",\"exists\":"+flag(l)+",\"points\":"+num(events.size())+"}");
        }
        return fields+",\"part_count\":"+num(parts.size())+",\"parts\":["+ps+"],\"lanes\":["+lanes+"]}";
    }
    Input in{h,root,t,clock,req,saved?saved->pts:pts,saved,test};
    in.d.put(root.po);in.d.put(t);in.d.name(trackLabel(t));timeKey(in.d,clock);
    if(req.slot<=3)return prepareLane(in,fields);
    return prepareMidi(in,fields);
}
void executeDirect(const CuHost* h,const Request& req,const Plan* saved,const Points& pts,bool test,S& out){
    try{out=directImpl(h,req,saved,pts,test);}
    catch(const Failure& e){out=fail(e.code);}
    catch(...){out=fail("timeline_check_required");}
}
bool checkedDirect(const CuHost* h,const Request& req,const Plan* saved,const Points& pts,bool test,S& out)noexcept{
    __try{executeDirect(h,req,saved,pts,test,out);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
S directQuery(const CuHost* h,const Request& req,const std::optional<Plan>& saved,const Points& pts,bool test){
    S out;if(!checkedDirect(h,req,saved?&*saved:nullptr,pts,test,out))return fail("timeline_check_required");
    return out;
}
