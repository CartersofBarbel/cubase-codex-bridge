// UI thread only. Restore tickets and event edits never appear as new approvals.
Panel snapshot(const CuHost* h,int index) {
    Panel v;
    v.projectService=cuGetProjectApi(h)!=nullptr;
    v.count=journal.count;v.recent=journal.recent;v.lastRequest=journal.lastRequest;
    const auto now=GetTickCount64();
    std::vector<std::pair<uint64_t,const Plan*>> list;
    for(auto& [id,p]:edits)if(p.published && p.expires>now)list.emplace_back(id,&p);
    std::sort(list.begin(),list.end(),[](auto a,auto b){return a.second->serial>b.second->serial;});
    v.pending=int(list.size());v.running=isRunning();
    if(!v.running && !v.pending)return v;
    v.index=std::clamp(index,0,std::max(0,v.pending-1));
    const Plan& p=v.running?live.plan:*list[v.index].second;
    v.serial=p.serial;
    if(!v.running){
        v.ticket=list[v.index].first;
        v.remaining=uint32_t((p.expires-now+999)/1000);
        const auto it=ids.find(h->activeTrack());
        v.selected=it!=ids.end() && it->second==p.req.track;
    }
    v.curve=p.req.op==PlanCurve || p.req.op==PlanQcCurve;
    v.autoWrite=p.canArm && !p.writeBefore;
    v.quick=p.req.op==PlanQuick || p.req.op==PlanQcCurve;
    v.track=p.trackName;v.source=p.source;v.label=p.label;v.slot=p.req.slot;
    v.from=p.from;v.to=p.to;v.before=p.before;v.after=p.after;
    if(v.curve){
        v.size=std::min(p.req.limit,32u);
        std::copy_n(p.pts.p,v.size,v.points.begin());
        if(v.running && live.begun && v.size)
            v.progress=uint32_t(std::min<uint64_t>(now-live.start,v.points[v.size-1].ms));
    }
    return v;
}
bool permission(const CuHost* h) {
    if(!CU_HOST_HAS_FN(h,projectDir))return false;
    char folder[4096]{};
    const int n=h->projectDir(folder,sizeof folder);
    return inScope(h,folder,n);
}
S query(const CuHost* h,const Request& r,const Points& pts) {
    journal.lastRequest=GetTickCount64();
    return execute(h,r,pts);
}
bool decide(const CuHost* h,uint64_t id,Decision action) {
    if(!id || isRunning())return false;
    auto it=edits.find(id);
    if(it==edits.end() || !it->second.published || it->second.expires<=GetTickCount64())return false;
    const auto& p=it->second;
    if(action==Decision::Discard){
        record(Activity::Discard,p);
        edits.erase(it);
        return true;
    }
    const auto here=ids.find(h->activeTrack());
    if(here==ids.end() || here->second!=p.req.track || !permission(h))return false;
    // The reviewed card explicitly offers Auto W when it is available.
    // Neither the manual nor the Auto W action sends a transport command.
    const bool curve=p.req.op==PlanCurve || p.req.op==PlanQcCurve;
    const auto op=(p.canArm && !p.writeBefore)?ApplyAutoWrite:uint32_t(curve?ApplyCurve:Apply);
    auto result=execute(h,{magic,op,id,0,0,0,0},{});
    return result.starts_with("{\"ok\":true");
}
