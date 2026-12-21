struct Receipt {
    unsigned op;
    Message old,changed;
};
std::vector<Receipt> unpack(const Input& in){
    need(in.pts.delta&&in.pts.delta->size()==in.req.limit&&!in.req.reserved,"no_local_version");
    std::vector<Receipt> rows;
    int refs=0,updates=0,cc=0,ks=0;
    for(auto& d:*in.pts.delta){
        need(d.op<=4&&d.ch<=15&&d.key<=127&&d.value<=127&&d.begin<=d.end&&d.end<=2000000000,"invalid_version");
        if(d.op<2)++refs;
        if(d.op==1)++updates;
        if(d.op==2){++ks;need(d.key>=24&&d.key<=30&&d.end-d.begin<=120&&d.value>0&&d.value<=126,"invalid_control");}
        if(d.op>=3){++cc;need(allowedCC(d.key)&&d.begin==d.end,"unsupported_controller");}
        else need(d.begin<d.end&&d.value>0,"invalid_midi_value");
        Message from{nullptr,in.clock.secondsAt(d.begin),in.clock.secondsAt(d.end),int(d.op>=3),int(d.ch),int(d.key),int(d.value)};
        auto to=from;
        if(d.op==1){
            need(d.newValue>=1&&d.newValue<=127&&d.newBegin<d.newEnd&&d.newEnd<=2000000000&&
                std::abs(int64_t(d.newBegin)-d.begin)<=7680&&std::abs(int64_t(d.newEnd-d.newBegin)-(d.end-d.begin))<=7680,"transfer_out_of_range");
            to.t=in.clock.secondsAt(d.newBegin);to.off=in.clock.secondsAt(d.newEnd);to.value=int(d.newValue);
        }
        rows.push_back({d.op,from,to});
    }
    need(refs&&(updates||ks||cc)&&ks<=32,"invalid_transfer");
    return rows;
}
bool fits(const Part& part,const std::vector<Receipt>& delta){
    for(auto& row:delta)if(!inside(part,row.old)||!inside(part,row.changed))return false;
    return true;
}
bool matchReturn(const Input& in,const std::vector<Receipt>& rows,const std::vector<Message>& events,Batch& b){
    need(rows.size()*events.size()<=8000000,"edit_range_too_large");
    auto closeTick=[&](double x,double y){return std::abs(in.clock.beatAt(x)-in.clock.beatAt(y))*resolution<=0.504;};
    std::unordered_map<PO*,bool> touched;
    for(auto& d:rows){
        if(d.op==2||d.op==3){b.add.push_back(d.old);continue;}
        const Message* matched=nullptr;
        for(auto& m:events){
            if(m.type==d.old.type&&m.ch==d.old.ch&&m.key==d.old.key&&m.value==d.old.value&&
                closeTick(m.t,d.old.t)&&closeTick(m.off,d.old.off)){
                if(matched)return false;
                matched=&m;
            }
        }
        if(!matched)return false;
        if(!d.op)continue;
        if(touched[matched->po])return false;
        touched[matched->po]=true;
        if(d.op==4){b.remove.push_back(*matched);continue;}
        Message edited=*matched;edited.value=d.changed.value;
        if(!sameTime(d.old.t,d.changed.t))edited.t=d.changed.t;
        if(!sameTime(d.old.off,d.changed.off))edited.off=d.changed.off;
        b.adjust.push_back({*matched,edited});
    }
    for(auto& d:rows){
        if(!d.op||d.op==4)continue;
        for(auto& m:events){
            if(m.type!=d.changed.type||m.ch!=d.changed.ch||touched.count(m.po))continue;
            if(d.op==2){
                if(m.key>=24&&m.key<=30&&m.off>d.old.t-1e-8&&m.t<d.old.off+1e-8)return false;
            }else if(m.key==d.changed.key){
                if(m.type?closeTick(m.t,d.changed.t):(m.off>d.changed.t+timeTolerance&&m.t<d.changed.off-timeTolerance))return false;
            }
        }
    }
    return true;
}
unsigned findReturnPart(const Input& in,const std::vector<Part>& parts,const std::vector<Receipt>& rows,Batch& batch){
    unsigned index=0;
    for(unsigned j=0;j<parts.size();j++){
        auto& p=parts[j];
        if(in.req.offset&&j+1!=in.req.offset)continue;
        if(!fits(p,rows))continue;
        auto ctx=context(in.root,p.obj);
        if(!ctx)continue;
        Batch test;if(!matchReturn(in,rows,midiData(p.obj,ctx),test))continue;
        need(!index,"ambiguous_live_part");
        index=j+1;batch=std::move(test);
    }
    need(index,"no_exact_live_part_match");
    return index;
}
