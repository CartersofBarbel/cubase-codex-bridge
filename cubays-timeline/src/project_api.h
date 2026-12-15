#pragma once
#include "score_time.h"
// Host object contracts from Cubays 0.16.3 and Johann-Peter Hartmann's cubase-mcp
// docs/internals.md, adapted for Windows Steinberg FUnknown. UI thread only.
// Only typed project interfaces. Clients never supply any host pointer, interface or method.
namespace Steinberg {
class FUnknown {public:
    virtual int queryInterface(const void*,void**)=0;
    virtual unsigned addRef()=0;
    virtual unsigned release()=0;
};
class IProjectObject2:public FUnknown {};
class IProject4:public FUnknown {};
class ITrack:public FUnknown {};
class IMidiEvent:public FUnknown {};
class ICurvePoint:public FUnknown {};
class IMidiPart:public FUnknown {};
class MRoot:public FUnknown {};
class MInstrumentTrackEvent:public FUnknown {};
class MAudioTrackEvent:public FUnknown {};
class MMidiTrackEvent:public FUnknown {};
class MFolderTrack:public FUnknown {};
class MMidiPartEvent:public FUnknown {};
class MMidiNote:public FUnknown {};
class MParamEvent:public FUnknown {};
class MDeviceTrackEvent:public FUnknown {};
class MAutomationTrackEvent:public FUnknown {};
class MMidiController:public FUnknown {};
class IProjectEdit:public FUnknown {};
class IAutomation:public FUnknown {};
class IAutomationTrack:public FUnknown {};
class ITempoTrack:public FUnknown {};
class ISignatureTrack:public FUnknown {};
}
namespace timeline {
using namespace Steinberg;
using PO=IProjectObject2;
using U=FUnknown;
constexpr GUID objectId{0x744BD8D2,0x5042,0x4DB1,{0xB1,0x82,0xEE,0x91,0x03,0x92,0x87,0x74}};
constexpr GUID classesId{0xEEC89683,0x80DB,0x4336,{0x91,0x77,0x27,0x3E,0x13,0x8A,0x76,0x3B}};
constexpr GUID midiId{0x280D584E,0x88EF,0x43EC,{0x90,0x8F,0x7C,0x22,0xAE,0x69,0x94,0xFB}};
template<class T=U> T* query(U* x,const GUID& g) {
    void* b=nullptr;
    if(!x||x->queryInterface(&g,&b)!=0||!b)return nullptr;
    return static_cast<T*>(b);
}
template<class T=U> T* as(U* x,const GUID& g) {
    T* b=query<T>(x,g);
    if(b)b->release();
    return b;
}
template<int slot,class Ret,class... A>
Ret method(void* self,A... a){
    using Fn=Ret(*)(void*,A...);
    auto addr=(*reinterpret_cast<void***>(self))[slot];
    return reinterpret_cast<Fn>(addr)(self,a...);
}
inline bool match(const CuHost* h,void* p,const char* name,unsigned offset){
    if(!p)return false;
    // The four class identities live for the lifetime of the Cubase executable.
    // Cubays resolves each from the image. Do that only once per bridge load.
    static std::unordered_map<std::string,void*> tables;
    auto& table=tables[std::string(name)+std::to_string(offset)];
    if(!table)table=h->vtable(name,offset);
    return table&& *reinterpret_cast<void**>(p)==table;
}
struct Root {
    U* service=nullptr;
    IProject4* project=nullptr;
    PO* po=nullptr;
    U* host=nullptr;
    int stage=0;
};
Root rootFor(const CuHost* h){
    Root r{};
    if(!h->hostVersion||strcmp(h->hostVersion,"16.0.5.174")||!h->resolve||!h->vtable)return r;
    r.stage=1;
    auto pp=static_cast<U**>(h->resolve("gProject"));
    if(!pp||!match(h,*pp,".?AVMProject@Steinberg@@",0))return r;
    r.service=*pp;r.stage=2;
    auto base=*reinterpret_cast<unsigned char**>(reinterpret_cast<char*>(*pp)+0xf8);
    if(!match(h,base,".?AVMRoot@Steinberg@@",0)||!match(h,base+0x98,".?AVMRoot@Steinberg@@",0x98))return r;
    r.stage=3;
    r.project=reinterpret_cast<IProject4*>(base+0x98);
    r.po=as<PO>(r.project,objectId);
    if(!r.po)return r;
    r.stage=4;
    if(dynamic_cast<void*>(r.po)!=base || dynamic_cast<void*>(r.project)!=base)return r;
    if(!match(h,r.po,".?AVMRoot@Steinberg@@",(unsigned)(reinterpret_cast<char*>(r.po)-reinterpret_cast<char*>(base))))return r;
    r.stage=5;
    if(!r.host){
        wchar_t module[96]={};
        swprintf_s(module,L"CubaysCore.%lu.dll",GetCurrentProcessId());
        if(auto core=GetModuleHandleW(module)){
            using Service=U*(*)();
            auto get=reinterpret_cast<Service>(GetProcAddress(core,"LocalTimelineCoreService_v1"));
            if(get)r.host=get();
        }
    }
    return r;
}
constexpr GUID tempoId{0x744BA1A4,0x81F4,0x4B37,{0xB0,0x70,0x29,0x29,0xFB,0x51,0x25,0x27}};
constexpr GUID sigId{0x08EB2289,0x6242,0x4422,{0x96,0xDF,0x63,0xD8,0xF7,0x70,0xBA,0xF2}};
constexpr GUID editId{0x3F322518,0x90F4,0x462A,{0xB9,0xE9,0x53,0x5C,0x45,0x4C,0x26,0x5E}};
constexpr GUID noteId{0x838CF1B8,0x1800,0x4443,{0x8C,0xA7,0x96,0xB5,0x3B,0x9E,0x12,0x38}};
constexpr GUID ctlId{0xFDFDD528,0x39AC,0x4721,{0x8A,0xE5,0x61,0xE2,0xFC,0xF7,0xFF,0x81}};
constexpr GUID pointId{0x501B33DD,0xB717,0x4533,{0xB7,0x93,0xE1,0x40,0x84,0x25,0x37,0x5F}};
struct Handle {
    U* p=nullptr;
    Handle(U* o):p(o){}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    ~Handle(){if(p)p->release();}
};
U* create(U* factory,const GUID& cls){
    U* out=nullptr;
    if(!factory||method<3,int>(factory,&cls,&out)!=0)return nullptr;
    return out;
}
std::vector<PO*> children(PO* parent){
    std::vector<PO*> list;
    if(!parent)return list;
    Handle it(method<28,U*>(parent));
    if(!it.p)return list;
    method<5,void>(it.p);
    while(list.size()<200000){
        auto item=method<3,PO*>(it.p);
        if(!item)return list;
        list.push_back(item);
    }
    throw std::length_error("event_limit");
}
void collect(PO* parent,std::vector<PO*>& tracks,int depth=0){
    if(depth>20||tracks.size()>8192)throw std::length_error("track_limit");
    for(auto o:children(parent)){
        if(dynamic_cast<ITrack*>(o))tracks.push_back(o);
        if(dynamic_cast<MFolderTrack*>(o))collect(o,tracks,depth+1);
    }
}
bool hasMidi(PO* t){return dynamic_cast<MMidiTrackEvent*>(t)||dynamic_cast<MInstrumentTrackEvent*>(t);}
bool hasAudioChannel(PO* t){return dynamic_cast<MAudioTrackEvent*>(t)||dynamic_cast<MInstrumentTrackEvent*>(t)||dynamic_cast<MDeviceTrackEvent*>(t);}
std::string trackLabel(PO* track){
    if(!dynamic_cast<ITrack*>(track))return {};
    auto name=method<10,const wchar_t*>(track);
    if(!name)return {};
    size_t n=wcsnlen(name,512);if(!n||n==512)return {};
    char buffer[2048]={};
    int len=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,int(n),buffer,sizeof buffer,nullptr,nullptr);
    return len>0?std::string(buffer,len):std::string{};
}
U* context(Root r,PO* target){return method<16,U*>(r.project,target);}
double start(PO* o,U* ctx){return method<20,double>(o,ctx);}
double end(PO* o,U* ctx){return method<24,double>(o,ctx);}
U* automation(PO* track){
    if(auto ti=dynamic_cast<ITrack*>(track))return method<6,U*>(ti);
    return nullptr;
}
PO* lane(U* a,int which,bool add=false){
    if(!a||which<0||which>2)return nullptr;
    auto obj=method<4,U*>(a,which,int(add));
    return obj?as<PO>(obj,objectId):nullptr;
}
Clock projectClock(Root r) {
    Clock c;bool ramps=false;
    U* t=method<13,U*>(r.project);U* s=method<14,U*>(r.project);
    if(auto po=as<PO>(t,objectId)){
        if(method<10,unsigned char>(t))c.tempo.push_back({0.,method<8,float>(t)});
        else if(auto ctx=context(r,po)){
            for(auto e:children(po))if(auto tm=as(e,tempoId)){
                c.tempo.push_back({start(e,ctx),method<3,float>(tm)});
                ramps|=(method<5,int>(tm)&255)!=0;
            }
        }
    }
    if(auto po=as<PO>(s,objectId))if(auto ctx=context(r,po)){
        for(auto e:children(po))if(auto sg=as(e,sigId)){
            c.sig.push_back({start(e,ctx),method<3,short>(sg),method<4,short>(sg)});
        }
    }
    c.finish(ramps);return c;
}
struct Info {
    int stage=0,tracks=0,midi=0,folders=0,host=0,parts=0,notes=0,matched=0,controllers=0;
    int autoIf=0,lanes=0,points=0,tempo=0,sig=0,clock=0,ramp=0,edit=0,cc=0,curve=0,note=0,additional=0,parents=0;
};
Info inspect(const CuHost* h){
    Info t{};
    Root r=rootFor(h);t.stage=r.stage;
    if(r.stage!=5)return t;
    t.host=!!r.host;
    std::vector<PO*> tracks;collect(r.po,tracks);
    t.tracks=(int)tracks.size();
    std::vector<CuTrack> listed(h->trackList(nullptr,0));
    if(!listed.empty()&&int(listed.size())!=h->trackList(listed.data(),int(listed.size())))return t;
    std::vector<std::string> names;
    for(auto o:tracks){
        names.push_back(trackLabel(o));
        if(dynamic_cast<MFolderTrack*>(o))++t.folders;
        if(hasMidi(o)){
            ++t.midi;
            for(auto part:children(o)){
                if(!dynamic_cast<MMidiPartEvent*>(part))continue;
                ++t.parts;
                for(auto child:children(part)){
                    if(dynamic_cast<MMidiNote*>(child))++t.notes;
                    if(dynamic_cast<MMidiController*>(child))++t.controllers;
                }
            }
        }
        if(hasAudioChannel(o))if(auto a=automation(o)){
            ++t.autoIf;
            for(auto sub:children(o))if(dynamic_cast<MAutomationTrackEvent*>(sub))++t.additional;
            if(auto parent=dynamic_cast<PO*>(a);parent&&parent!=o)++t.parents;
            for(int i=0;i<3;i++)if(auto l=lane(a,i)){
                ++t.lanes;
                for(auto p:children(l))if(dynamic_cast<ICurvePoint*>(p))++t.points;
            }
        }
    }
    for(auto ct:listed){
        char name[1024]={};h->trackName(ct,name,sizeof name);name[1023]=0;
        if(name[0]&&std::count(names.begin(),names.end(),std::string(name))==1)++t.matched;
    }
    t.stage=6;
    auto tt=method<13,U*>(r.project);
    auto st=method<14,U*>(r.project);
    if(auto tpo=as<PO>(tt,objectId)){
        t.clock|=1;
        for(auto o:children(tpo))if(auto tm=as(o,tempoId)){
            ++t.tempo;
            if((method<5,int>(tm)&255)!=0)++t.ramp;
        }
    }
    if(auto spo=as<PO>(st,objectId)){
        t.clock|=2;
        for(auto o:children(spo))if(as(o,sigId))++t.sig;
    }
    auto map=projectClock(r);
    t.clock=(map.ticks?1:0)|(map.bars?2:0);
    t.stage=7;
    if(r.host){
        Handle ed(create(r.host,editId)),note(create(r.host,noteId)),ctl(create(r.host,ctlId)),pt(create(r.host,pointId));
        t.edit=!!ed.p;
        t.note=note.p&&as(note.p,objectId)&&as(note.p,midiId);
        t.cc=ctl.p&&as(ctl.p,objectId)&&as(ctl.p,midiId);
        t.curve=pt.p&&as(pt.p,objectId)&&dynamic_cast<ICurvePoint*>(as<PO>(pt.p,objectId));
    }
    return t;
}
bool readInfo(const CuHost* h,Info* info) noexcept {
    __try{*info=inspect(h);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline std::string status(const CuHost* h){
    Info t{};
    if(!readInfo(h,&t))return R"({"ok":false,"error":"timeline_unavailable"})";
    char b[768]={};
    snprintf(b,sizeof b,R"({"ok":true,"stage":%d,"tracks":%d,"midi_tracks":%d,"folders":%d,"factory":%d,"midi_parts":%d,"paired_notes":%d,"cc":%d,"unique_matches":%d,"automation":%d,"lanes":%d,"points":%d,"clock":%d,"tempos":%d,"signatures":%d,"ramps":%d,"transaction":%d,"new_note":%d,"new_cc":%d,"new_point":%d,"nested_lanes":%d,"lane_containers":%d})",
             t.stage,t.tracks,t.midi,t.folders,t.host,t.parts,t.notes,t.controllers,t.matched,t.autoIf,t.lanes,t.points,t.clock,t.tempo,t.sig,t.ramp,t.edit,t.note,t.cc,t.curve,t.additional,t.parents);
    return b;
}
}
