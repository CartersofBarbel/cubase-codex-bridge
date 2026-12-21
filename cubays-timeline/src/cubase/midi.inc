// Only existing notes can be adjusted. The sole note-insert path is a whitelisted
// Ample v3 control key, scoped to an existing guitar attack and channel.
struct Message {
    PO* po=nullptr;
    double t=0,off=0;
    int type=0,ch=0,key=0,value=0; // type 0 note, 1 CC
};
struct Variation {Message original,after;};
struct Batch {
    std::vector<Variation> adjust;
    std::vector<Message> add,remove;
};
std::vector<Message> midiData(PO* part,U* ctx,Digest* digest=nullptr){
    std::vector<Message> result;
    for(auto p:children(part)){
        if(digest){digest->put(p);digest->put(method<12,unsigned char>(p));}
        int type=dynamic_cast<MMidiNote*>(p)?0:dynamic_cast<MMidiController*>(p)?1:-1;
        if(type<0)continue;
        U* e=as(p,midiId);need(e,"no_midi_interface");
        double a=start(p,ctx),b=type?a:end(p,ctx);
        int ch=method<4,unsigned char>(e,ctx)&15;
        int key=method<6,unsigned short>(e,ctx)&127;
        int value=method<8,int>(e,ctx)&127;
        need(std::isfinite(a)&&std::isfinite(b),"invalid_midi_value");
        result.push_back({p,a,b,type,ch,key,value});
        if(digest){digest->put(type);digest->put(a);digest->put(b);digest->put(ch);digest->put(key);digest->put(value);}
    }
    std::stable_sort(result.begin(),result.end(),[](auto& x,auto& y){return x.t<y.t;});
    return result;
}
bool sameMidi(std::vector<Message> a,std::vector<Message> b){
    if(a.size()!=b.size())return false;
    auto less=[](const Message& l,const Message& r){
        return std::tie(l.type,l.ch,l.key,l.value,l.t,l.off)<std::tie(r.type,r.ch,r.key,r.value,r.t,r.off);
    };
    std::sort(a.begin(),a.end(),less);std::sort(b.begin(),b.end(),less);
    for(size_t i=0;i<a.size();++i){
        const auto& x=a[i];const auto& y=b[i];
        if(x.type!=y.type||x.ch!=y.ch||x.key!=y.key||x.value!=y.value||!sameTime(x.t,y.t)||!sameTime(x.off,y.off))return false;
    }
    return true;
}
double delta(const Clock& c,double sec,int ticks){
    return ticks?c.secondsAt(c.beatAt(sec)*resolution+ticks):sec;
}
bool inside(const Part& part,const Message& m){
    return m.t>=part.a-timeTolerance && m.t<part.b && m.off<=part.b+timeTolerance && (m.type||m.off>m.t);
}
void planChange(const Input& in,Part part,const std::vector<Message>& events,Batch& b){
    auto& p=in.pts.p;
    unsigned first=p[0].ms,last=p[0].level;
    need(in.req.limit==3&&!in.req.reserved&&((!first&&!last)||(first>=1&&first<=last&&last-first<2048))&&
         p[1].ms<=252&&p[1].level<=15360&&p[2].ms<=15360&&!p[2].level,"invalid_note_edit");
    int vel=int(p[1].ms)-126,shift=int(p[1].level)-7680,length=int(p[2].ms)-7680;
    need(vel||shift||length,"empty_edit");
    auto projected=events;
    unsigned ordinal=0;
    for(auto& m:projected){
        if(m.type)continue;
        ++ordinal;
        if(first?(ordinal<first||ordinal>last):!method<12,unsigned char>(m.po))continue;
        Message old=m;
        need(inside(part,old),"trimmed_note_unsupported");
        m.t=delta(in.clock,m.t,shift);m.off=delta(in.clock,m.off,shift+length);m.value+=vel;
        need(inside(part,m),"outside_part");
        need(m.value>=1&&m.value<=127,"velocity_out_of_range");
        b.adjust.push_back({old,m});
    }
    need(ordinal>=last&&!b.adjust.empty()&&b.adjust.size()<=2048,"note_selection_unavailable");
    if(shift||length){
        need(projected.size()<=20000&&projected.size()*b.adjust.size()<=2000000,"edit_range_too_large");
        for(auto& change:b.adjust)for(auto& n:projected){
            auto& m=change.after;
            if(!n.type&&n.po!=m.po&&n.key==m.key&&n.ch==m.ch)
                need(m.off<=n.t+1e-8||n.off<=m.t+1e-8,"would_overlap_same_pitch");
        }
    }
}
void planSwitch(const Input& in,Part part,const std::vector<Message>& events,Batch& b,S& fields){
    auto& p=in.pts.p;
    unsigned ordinal=p[0].ms,model=p[0].level,how=p[1].ms,lead=p[1].level,strength=p[2].ms,flags=p[2].level;
    need(in.req.limit==3&&!in.req.reserved&&model<3&&how>0&&how<=8&&lead>=1&&lead<=120&&strength>=1&&strength<=126&&flags<=7,"unknown_ample_mapping");
    need(how!=8||model!=0,"not_in_agtc_map");
    const int keys[]={0,24,25,26,27,27,28,29,30};
    int ctrl=keys[how],lo=40,hi=model==0?85:86;
    if(how==2){lo=model==1?40:52;hi=83;}
    if(how==4||how==5||how==8)lo=42;
    if(how==6)lo=41;
    const Message* target=nullptr;
    if(ordinal){
        for(auto& m:events)if(!m.type&&m.key>=40&&!--ordinal){target=&m;break;}
    }else{
        for(auto& m:events)if(!m.type&&m.key>=40&&method<12,unsigned char>(m.po)){
            need(!target,"multiple_attacks_at_target");target=&m;
        }
    }
    need(target,"note_not_found");
    auto& hit=*target;need(inside(part,hit),"trimmed_note_unsupported");
    bool legato=how==6||how==7;
    bool slide=how==4||how==5;
    const double boundary=how==5?hit.off:hit.t;
    const double t=delta(in.clock,boundary,-int(lead));
    need(t>=part.a-timeTolerance&&(how!=5||t>hit.t),"insufficient_lead");
    int simultaneous=0,destinations=0,previous=24;
    double next=1.e99,until=0;
    for(auto& m:events){
        if(m.type||m.ch!=hit.ch)continue;
        if(24<=m.key&&m.key<=30){
            if(m.t<t&&m.off<=t)previous=m.key;
            need(m.t>boundary+1e-8||m.off<t-1e-8,"existing_switch_in_window");
            continue;
        }
        if(m.key<40)continue;
        if(sameTime(m.t,hit.t)){
            ++simultaneous;need(m.key>=lo&&m.key<=hi,"outside_ample_range");
            if(how==1||how==2)need(m.value!=127,"velocity_triggers_alternate_technique");
        }
        if(&m==target)continue;
        need(m.t<t||m.t>=boundary,"other_note_in_lead_window");
        if(m.t>hit.t)next=std::min(next,m.t);
        if(slide)need(m.t>t||m.off<=t,"ambiguous_slide");
        if(m.t<hit.t&&m.off>hit.t)need(!legato&&m.key!=hit.key,"overlapping_attack");
        if(legato&&m.t>hit.t&&m.t<hit.off){
            need(m.key!=hit.key&&lo<=m.key&&m.key<=hi,"invalid_legato_destination");
            ++destinations;until=m.t;
        }
    }
    need(simultaneous==1||((flags&2)&&how<=3),"multiple_attacks_at_target");
    if(legato){
        need((flags&4)!=0,"confirm_same_string");need(destinations==1,"needs_overlapping_destination");
        for(auto& m:events)if(!m.type&&m.ch==hit.ch&&m.key>=24&&m.key<=30)
            need(m.t<hit.t||m.t>until,"existing_switch_in_window");
    }
    auto insertSwitch=[&](int key,double at,double stop){
        Message sw{nullptr,at,std::min(stop,delta(in.clock,at,std::max(1,int(lead)/2))),0,hit.ch,key,int(strength)};
        need(inside(part,sw),"outside_part");b.add.push_back(sw);
    };
    insertSwitch(ctrl,t,boundary);
    if(!slide&&!legato&&(flags&1)&&next<part.b){
        bool restore=true;
        for(auto& m:events)if(!m.type&&m.ch==hit.ch&&m.key>=24&&m.key<=30&&m.t>hit.t&&m.t<=next)restore=false;
        if(restore){
            need(previous<27||previous==30,"prior_switch_is_momentary");
            double at=std::max(delta(in.clock,hit.t,1),delta(in.clock,next,-int(lead)));
            need(at<next,"no_restore_window");
            insertSwitch(previous,at,next);
        }
    }
    fields+=",\"affected_attack_size\":"+num(simultaneous)+",\"switches\":"+num(b.add.size());
}
void planControl(const Input& in,Part part,const std::vector<Message>& events,Batch& b){
    unsigned packed=in.req.reserved;
    int cc=packed&127,ch=(packed>>8)&15,step=packed>>12;
    need(!(packed&128)&&allowedCC(cc)&&step>0&&step<=1920&&in.req.limit>=2,"unsupported_controller");
    need(std::any_of(events.begin(),events.end(),[&](auto& m){return m.ch==ch&&!m.type;}),"no_notes_on_channel");
    auto put=[&](unsigned when,int v){
        double sec=in.clock.secondsAt(when);
        Message m{nullptr,sec,sec,1,ch,cc,v};
        need(inside(part,m)&&b.add.size()<2048,"outside_part_or_too_many_cc");
        b.add.push_back(m);
    };
    auto p=in.pts.p;
    for(unsigned j=0;j<in.req.limit;j++){
        auto point=p[j];need(point.level<=127&&point.ms<=2000000000,"bad_point");
        if(j){
            auto prev=p[j-1];
            need(prev.ms<point.ms&&(point.ms-prev.ms)/step<12000,"bad_point_range");
            if(cc!=64)for(unsigned q=prev.ms+step;q<point.ms;q+=step){
                int v=int(std::round(prev.level+(double(point.level)-prev.level)*(q-prev.ms)/(point.ms-prev.ms)));
                if(v!=b.add.back().value)put(q,v);
            }
        }
        put(point.ms,point.level);
    }
    for(auto& m:events)if(m.type&&m.key==cc&&m.ch==ch&&m.t>=b.add.front().t-timeTolerance&&m.t<=b.add.back().t+timeTolerance)b.remove.push_back(m);
    need(b.remove.size()<=2048,"too_many_points");
}

void queueNew(Transaction& tr,U* ctx,const Message& m){
    need(m.type?(allowedCC(m.key)&&m.value>=0&&m.value<=127):(m.key>=24&&m.key<=30&&m.value>=1&&m.value<=126),"invalid_control");
    U* obj=create(tr.root.host,m.type?ctlId:noteId);
    auto po=as<PO>(obj,objectId);auto me=as(obj,midiId);
    need(po&&me,"midi_interface");
    method<7,int>(me,ctx,m.key,(U*)nullptr);
    method<9,int>(me,ctx,m.value,(U*)nullptr);
    if(m.ch)method<5,int>(me,ctx,m.ch,(U*)nullptr);
    method<21,int>(po,ctx,m.t,(U*)nullptr);
    if(!m.type)method<25,int>(po,ctx,m.off,(U*)nullptr);
    tr.insert(ctx,obj);
}
#include "return.inc"
S prepareMidi(Input& in,S fields){
    auto parts=partsOf(in.root,in.track);
    Batch b;
    auto n=in.req.offset;
    if(in.req.slot==7){
        auto rows=unpack(in);
        n=findReturnPart(in,parts,rows,b);
        fields+=",\"matched_existing_part\":true";
    }else if(!n){
        for(unsigned j=0;j<parts.size();++j)if(method<12,unsigned char>(parts[j].obj)){
            need(!n,"ambiguous_live_part");n=j+1;
        }
    }
    need(n>=1&&n<=parts.size(),"part_not_found");
    auto part=parts[n-1];
    auto ctx=context(in.root,part.obj);need(ctx,"missing_part_context");
    in.d.put(part.obj);in.d.put(part.a);in.d.put(part.b);
    auto old=midiData(part.obj,ctx,&in.d);
    switch(in.req.slot){
        case 4:planChange(in,part,old,b);break;
        case 5:planSwitch(in,part,old,b,fields);break;
        case 6:planControl(in,part,old,b);break;
        case 7:break;
        default:throw Failure{"unsupported_edit"};
    }
    std::vector<Message> expected;
    std::unordered_map<PO*,Message> changes;
    for(auto& e:b.adjust)changes[e.original.po]=e.after;
    for(auto& e:b.remove)changes[e.po]=Message{};
    for(auto& m:old){
        auto i=changes.find(m.po);
        if(i==changes.end())expected.push_back(m);
        else if(i->second.po)expected.push_back(i->second);
    }
    expected.insert(expected.end(),b.add.begin(),b.add.end());
    need(!sameMidi(expected,old),"no_change");
    fields+=",\"part_no\":"+num(n)+",\"affected_note_count\":"+num(b.adjust.size())+
        ",\"cc_replaced\":"+num(b.remove.size())+",\"cc_written\":"+num(std::count_if(b.add.begin(),b.add.end(),[](auto& m){return m.type==1;}))+
        ",\"control_keys_written\":"+num(std::count_if(b.add.begin(),b.add.end(),[](auto& m){return m.type==0;}))+",\"direct_to_part\":true";
    if(!in.saved)return in.issueOrCheck(fields);
    in.ready();
    constexpr auto label="Local Timeline - MIDI part";
    Group group(in.h);
    Transaction tr(in.root);
    for(auto& v:b.adjust){
        auto& a=v.original;auto& z=v.after;
        if(a.value!=z.value){auto ev=as(a.po,midiId);need(ev,"midi_interface");method<9,int>(ev,ctx,z.value,tr.edit.p);}
        if(!sameTime(a.t,z.t))method<21,int>(a.po,ctx,z.t,tr.edit.p);
        if(!sameTime(a.off-a.t,z.off-z.t))method<25,int>(a.po,ctx,z.off,tr.edit.p);
    }
    for(auto& m:b.remove)tr.remove(ctx,m.po);
    for(auto& m:b.add)queueNew(tr,ctx,m);
    tr.commit(label);
    bool verified=sameMidi(expected,midiData(part.obj,ctx));
    bool rollback=in.test||!verified;
    group.finish(rollback,label);
    bool reverted=!rollback||sameMidi(old,midiData(part.obj,ctx));
    return in.result(fields,verified,reverted);
}
