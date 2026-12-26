// Only included by model.cpp inside the private namespace. No mutation path
// accepts a path, arbitrary function, text command, or raw native handle.
namespace fs=std::filesystem;
struct Mapping {
    int generation=0;
    CuDeviceId device=0;
    bool operator==(const Mapping&) const = default;
};
Mapping mapping(const CuHost* h,CuInsert i) {
    Mapping m{};
    if(!i)return m;
    if(CU_HOST_HAS_FN(h,service) && CU_HOST_HAS_FN(h,paramInfo))
        m.generation=h->paramInfo(i,CU_PARAM_GENERATION,nullptr);
    auto pl=adapter::api.plugins;
    if(CU_SVC_HAS_FN(CuPluginsApi,pl,deviceIdOfInsert))m.device=pl->deviceIdOfInsert(i);
    return m;
}
bool sameProof(const CuProjectSnapshot& a,const CuProjectSnapshot& b) {
    return a.activation==b.activation && a.revision==b.revision;
}
struct Plan {
    CuProjectSnapshot file{};
    Mapping identity{};
    Request req{};
    Points pts{};
    uint64_t expires=0;
    uint64_t digest=0;
    double from=0, to=0;
    CuInsert instance=nullptr;
    uint32_t parameter=0;
    S source,label,trackName,before,after;
    uint64_t serial=0;
    bool published=false;
    bool canArm=false,readBefore=false,writeBefore=false;
};
#include "panel_state.inc"
std::unordered_map<uint64_t,Plan> edits;
fs::path utf8Path(const S& text){
    std::u8string data(text.size(),u8'\0');
    std::memcpy(data.data(),text.data(),text.size());
    return fs::path(data);
}
bool inScope(const CuHost* h,const char* folder,int length,CuProjectSnapshot* verified=nullptr) {
    try {
        if(!h->modDir || !*h->modDir || length<=0 || length>=4096 || !*folder) return false;
        auto mod=fs::path(h->modDir);
        if(!mod.has_filename())mod=mod.parent_path();
        auto dir=mod.parent_path().parent_path()/L"settings"/L"cubays_bridge";
        auto policy=dir/L"write-target.txt";
        for(const auto& path:{dir.parent_path(),dir,policy}){
            auto attr=GetFileAttributesW(path.c_str());
            if(attr==INVALID_FILE_ATTRIBUTES || (attr&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        }
        if(!fs::is_regular_file(policy) || fs::file_size(policy)>4096)return false;
        std::ifstream f(policy,std::ios::binary); S line;
        if(!std::getline(f,line))return false;
        if(!line.empty() && line.back()=='\r')line.pop_back();
        auto expected=utf8Path(line);
        auto actual=utf8Path(folder);
        if(!expected.is_absolute() || !actual.is_absolute() || !expected.has_filename() ||
           _wcsicmp(expected.extension().c_str(),L".cpr")!=0 || !fs::is_regular_file(expected) ||
           _wcsicmp(expected.parent_path().c_str(),actual.c_str())!=0) return false;
        if(fs::hard_link_count(expected)!=1) return false;
        for(auto p=expected; !p.empty() && p!=p.root_path();p=p.parent_path()) {
            auto attr=GetFileAttributesW(p.c_str());
            if (attr==INVALID_FILE_ATTRIBUTES || attr&FILE_ATTRIBUTE_REPARSE_POINT)return false;
        }
        // With 1.3, a failed file proof can never fall through to folder permission.
        if(auto api=cuGetProjectApi(h)) {
            if(!CU_SVC_HAS_FN(CuProjectApi,api,snapshot) || !CU_SVC_HAS_FN(CuProjectApi,api,matches))return false;
            CuProjectSnapshot stamp{};stamp.structSize=sizeof stamp;
            if(api->snapshot(h,&stamp)!=CU_PROJECT_OK || !stamp.activation || !stamp.revision ||
               api->matches(h,&stamp,line.c_str())!=CU_PROJECT_OK)return false;
            if(verified)*verified=stamp;
            return true;
        }
        // Legacy SDK: projectDir is the only project key.
        // Reject a folder with more than one loadable project.
        int found=0;
        for(auto& entry:fs::directory_iterator(actual)){
            auto ext=entry.path().extension().wstring();
            if(!_wcsicmp(ext.c_str(),L".cpr")||!_wcsicmp(ext.c_str(),L".bak")||!_wcsicmp(ext.c_str(),L".npr")) ++found;
        }
        return found==1;
    } catch(...) {return false;}
}
S issue(Plan p,bool back) {
    uint64_t id=0;
    std::erase_if(edits,[](auto& it){return it.second.expires<=GetTickCount64();});
    if(edits.size()>=128)return {};
    if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&id),sizeof id,BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0 || !id || edits.count(id))return {};
    p.expires=GetTickCount64()+(back?1800000:120000);
    if(!back && displayable(p))p.serial=++previewSerial;
    edits.emplace(id,p);
    char b[25]={}; snprintf(b,sizeof b,"%c%016llx",p.req.op==PlanTimeline?'y':(p.req.op==PlanCurve||p.req.op==PlanQcCurve)?'a':'e',(unsigned long long)id); return b;
}
bool normalized(double x) {return std::isfinite(x)&&x>=0&&x<=1;}
S edit(const CuHost* h,CuTrack t,const Request& r,const std::optional<Plan>& plan,S out,const CuProjectSnapshot& file) {
    const bool quick=r.op==PlanQuick;
    Plan c; c.req=r;c.file=file;
    c.to=plan?plan->to:double(r.limit)/1e9;
    if(!normalized(c.to))return fail("bad_value");
    char tn[1024]={}; h->trackName(t,tn,sizeof tn);tn[sizeof tn-1]=0;c.trackName=tn;
    char before[512]={},after[512]={};
    int slot=(int)r.slot-1;CuTrackQcSlot q[CU_QC_SLOTS]={};
    if(quick) {
        if(!CU_HOST_HAS_FN(h,trackQcRead)||!CU_HOST_HAS_FN(h,trackQcEdit)||!CU_HOST_HAS_FN(h,trackQcHeader))return fail("quick_controls_unavailable");
        int flags=0; q[0].structSize=sizeof q[0];
        if(h->trackQcRead(t,q,CU_QC_SLOTS,&flags)<=slot || !q[slot].assigned)return fail("unassigned_control");
        if(flags & CU_TRACK_QC_FLAG_LEARNING)return fail("learn_is_active");
        int32_t w=0;
        if(h->trackQcHeader(t,"QCWriteAll",0,&w)<0||w!=0)return fail("automation_write_enabled_or_unknown");
        auto& a=q[slot];a.target[sizeof a.target-1]=a.name[sizeof a.name-1]=a.value[sizeof a.value-1]=0;
        c.source=a.target;c.label=a.name;c.instance=a.insert;c.parameter=a.paramId;c.from=a.normalized;
        snprintf(before,sizeof before,"%s",a.value);
    } else {
        if(!CU_HOST_HAS_FN(h,paramBeginEdit) || !CU_HOST_HAS_FN(h,paramPerformEdit) || !CU_HOST_HAS_FN(h,paramEndEdit) || !CU_HOST_HAS_FN(h,insertTopbarState))return fail("unsupported_host");
        if(h->insertCount(t)<=slot || !(c.instance=h->insertAt(t,slot)))return fail("empty_slot");
        CuInsert i=c.instance;
        if(!h->insertActive(i))return fail("insert_inactive");
        CuInsertTopbarState bar{}; bar.structSize=sizeof bar;
        if(h->insertTopbarState(i,&bar)!=0 || bar.writeActive || bar.writeEnabled)return fail("automation_write_enabled_or_unknown");
        CuParamInfo p{};
        if(r.offset>=(unsigned)h->paramCount(i)||h->paramInfo(i,(int)r.offset,&p)!=0 || p.id!=r.reserved)return fail("parameter_changed");
        // VST3 read-only, hidden, program-change and bypass switches are not faders.
        if((p.flags & (2|16|32768|65536))!=0) return fail("not_writable_fader");
        if(p.stepCount>0 && std::abs(c.to*p.stepCount-std::round(c.to*p.stepCount))>0.00001)return fail("use_discrete_step");
        double base=0;
        if(CU_HOST_HAS_FN(h,paramRootValue) && h->paramRootValue(i,p.id,&base)==1)return fail("modulation_active");
        char title[1024]={};h->insertName(i,title,sizeof title);title[sizeof title-1]=0;
        p.title[sizeof p.title-1]=0;
        c.source=title;c.label=p.title;c.parameter=p.id;c.from=h->paramGet(i,p.id);
        if(!normalized(c.from))return fail("bad_current_value");
        h->paramToString(i,p.id,c.from,before,sizeof before);
        h->paramToString(i,p.id,c.to,after,sizeof after);
    }
    if(!normalized(c.from))return fail("bad_current_value");
    c.identity=mapping(h,c.instance);
    if(c.identity.generation<0)return fail("parameter_changed");
    before[sizeof before-1]=0; after[sizeof after-1]=0;
    out+=",\"control\":"+quote(quick?"quick_control":"insert_parameter")+",\"slot\":"+num(r.slot)+
        ",\"source\":"+quote(c.source.c_str())+",\"parameter\":"+quote(c.label.c_str())+
        ",\"before\":"+number(c.from)+",\"requested\":"+number(c.to)+
        ",\"before_display\":"+quote(before)+",\"requested_display\":"+quote(after);
    if(!plan) {
        c.before=before;c.after=after;
        S ticket=issue(c,false);
        if(ticket.empty())return fail("preview_queue_full");
        return out+",\"applied\":false,\"expires_seconds\":120,\"ticket\":"+quote(ticket.c_str())+"}";
    }
    if(c.identity!=plan->identity || c.source!=plan->source || c.label!=plan->label || c.trackName!=plan->trackName ||
       c.parameter!=plan->parameter || c.instance!=plan->instance || std::abs(c.from-plan->from)>1e-7)
        return fail("stale_preview");
    if(CU_HOST_HAS_FN(h,undoInProgress) && h->undoInProgress())return fail("undo_busy");
    // All validation and write-back occur in one UI callback.
    double result=0;
    if(quick) {
        if(h->trackQcEdit(t,slot,CU_QC_EDIT_BEGIN,0)<0)return fail("qc_begin_failed");
        int change=h->trackQcEdit(t,slot,CU_QC_EDIT_PERFORM,c.to);
        int end=h->trackQcEdit(t,slot,CU_QC_EDIT_END,0);
        if(change<0 || end<0 || h->trackQcRead(t,q,CU_QC_SLOTS,nullptr)<=slot || !q[slot].assigned)return fail("qc_verify_required");
        result=q[slot].normalized;
        q[slot].value[sizeof q[slot].value-1]=0;snprintf(after,sizeof after,"%s",q[slot].value);
    } else {
        h->paramBeginEdit(c.instance,c.parameter);
        h->paramPerformEdit(c.instance,c.parameter,c.to);
        h->paramEndEdit(c.instance,c.parameter);
        result=h->paramGet(c.instance,c.parameter);
        after[0]=0; if(normalized(result))h->paramToString(c.instance,c.parameter,result,after,sizeof after);
    }
    if(!normalized(result))return fail("verify_required");
    after[sizeof after-1]=0;
    record(std::abs(c.to-result)<1e-5?Activity::Applied:Activity::Check,c);
    auto back=c; back.from=result; back.to=c.from;
    S restore=issue(back,true);
    return out+",\"applied\":"+flag(std::abs(c.from-result)>1e-9)+",\"verified\":"+flag(std::abs(c.to-result)<1e-5)+
        ",\"actual\":"+number(result)+",\"actual_display\":"+quote(after)+",\"restore_ticket\":"+quote(restore.c_str())+"}";
}
