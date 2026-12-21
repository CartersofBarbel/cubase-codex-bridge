// UI thread only. Observe the native transport toolbar through Cubays skin
// factories. No view, keyboard simulation, or public transport command endpoint.
// Cubays 0.16.3: IController.lookupValue -> Binding::Value, IValue at +0x10.
struct TransportState {
    bool valid=false, playing=false, recording=false, punch=false, transition=false;
};
using TransportValues=std::array<Steinberg::FUnknown*,4>;
TransportValues transportValues{};
void releaseValues(TransportValues& values) noexcept {
    for(auto& v:values)if(v){v->release();v=nullptr;}
}
TransportState readValues(const TransportValues& values) noexcept {
    int data[4]{};
    __try {
        for(size_t i=0;i<values.size();++i){
            if(!adapter::checkedSlot(values[i],adapter::valueInt))return {};
            data[i]=cubays::native::vcall<int>(values[i],adapter::valueInt);
            if(data[i]!=0 && data[i]!=1)return {};
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){return {};}
    // The start and stop lamps can agree briefly during engine startup.
    return {data[0]!=data[1],data[0]!=0,data[2]!=0,data[3]!=0,data[0]==data[1]};
}
CuView bindTransport(void*,const CuSkinViewSite* site){
    if(!site || !adapter::checkedSlot(site->controller,adapter::lookupValue))return nullptr;
    constexpr const char* keys[]={"start","stop","record","punchIn"};
    // The controller is borrowed only during this callback. Keep owned
    // references to the four IValues, replacing them on toolbar rebuild.
    TransportValues next{};
    __try {
        for(size_t i=0;i<next.size();++i){
            auto value=cubays::native::vcall<char*>(site->controller,adapter::lookupValue,keys[i]);
            if(!value)break;
            auto iv=reinterpret_cast<Steinberg::FUnknown*>(value+adapter::valueOffset);
            if(!adapter::checkedSlot(iv,adapter::valueInt))break;
            iv->addRef();
            next[i]=iv;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){releaseValues(next);return nullptr;}
    if(readValues(next).valid)next.swap(transportValues);
    releaseValues(next);
    return nullptr;
}
void attachTransport(const CuHost* h){
    if(!adapter::api.ready||
       !CU_HOST_HAS_FN(h,skinTemplateExtend)||!CU_HOST_HAS_FN(h,skinViewRegister))return;
    if(h->skinViewRegister(h,"cubays_bridge.Transport",bindTransport,nullptr)<=0)return;
    const char* names[]={"CICommonTBTransportControls","TransportZoneMainControlsMaximum",
                         "TransportZoneMainControlsMedium","TransportZoneMainControlsMini"};
    for(int i=0;i<4;++i){
        CuSkinExtension ext{sizeof(ext),names[i],i?"<container>":"<legacy-container",CU_SKIN_LAST_CHILD,
                            "<view name=\"cubays_bridge.Transport\" size=\"0,0,0,0\"/>"};
        h->skinTemplateExtend(h,&ext);
    }
}
constexpr CommandSpec startSpec{"","Transport","Start"},stopSpec{"","Transport","Stop"};
TransportState transport() noexcept {
#ifdef BRIDGE_TESTING
    if(auto t=testTransport)return {t->available&&!t->transition,t->playing,t->recording,t->punch,t->transition};
#endif
    return readValues(transportValues);
}
bool canControl(const CuHost* h,const TransportState& s) {
    if(!s.valid || s.recording || s.punch || !CU_HOST_HAS_FN(h,setInsertWriteEnabled) ||
       !CU_HOST_HAS_FN(h,setInsertReadEnabled))return false;
#ifdef BRIDGE_TESTING
    if(testTransport)return true;
#endif
    ResolvedCommand c{};
    return s.playing || (prepareCommands(h) && lookup(&startSpec,&c) && lookup(&stopSpec,&c));
}
bool changePlayback(const CuHost* h,bool play) noexcept {
#ifdef BRIDGE_TESTING
    if(auto t=testTransport){
        if(play){++t->starts;if(t->failStart)return false;if(!t->delayed)t->playing=true;}
        else{++t->stops;if(t->failStop)return false;t->playing=false;}
        return true;
    }
#endif
    ResolvedCommand c{};
    if(!prepareCommands(h)||!lookup(play?&startSpec:&stopSpec,&c))return false;
    using Execute=unsigned long long (*)(void*,void*,int);
    return (int)reinterpret_cast<Execute>(c.method)(c.self,c.item,0)!=-1;
}
S transportInfo(const TransportState& s){
    S out=",\"transport_known\":"+flag(s.valid);
    if(s.valid)out+=",\"playing\":"+flag(s.playing)+",\"recording\":"+flag(s.recording)+",\"punch_in\":"+flag(s.punch);
    return out;
}
