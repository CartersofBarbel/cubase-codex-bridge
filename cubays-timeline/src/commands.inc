// Optional host command adapter. Same named symbols, build and method
// contracts as Cubays 0.16.3 loader/src/keycmd.cpp. No hooks, patching,
// generic command strings, key injection, COM automation or window focus.
struct CommandSpec {const char* id;const char* group;const char* name;};
constexpr CommandSpec allowedCommands[]={
 {"export_local_midi","File","Write MIDI File to Project Folder"},
 {"mute_selection","Edit","Mute Events"},
 {"unmute_selection","Edit","Unmute Events"},
 {"move_selection_to_cursor","Edit","Move to Cursor"},
 {"split_selection_at_cursor","Edit","Split at Cursor"},
 {"nudge_left","Nudge","Left"},
 {"nudge_right","Nudge","Right"},
 {"trim_start_left","Nudge","Start Left"},
 {"trim_start_right","Nudge","Start Right"},
 {"trim_end_left","Nudge","End Left"},
 {"trim_end_right","Nudge","End Right"},
 {"shift_left_frame","Process Project Logical Editor","Nudge Selected Parts or Events -1 Frame"},
 {"shift_right_frame","Process Project Logical Editor","Nudge Selected Parts or Events +1 Frame"},
 {"shorten_frame","Process Project Logical Editor","Resize Selected Events or Parts Length -1 Frame"},
 {"lengthen_frame","Process Project Logical Editor","Resize Selected Events or Parts Length +1 Frame"},
 {"lower_cycle_automation_1db","Process Project Logical Editor","Decrease Volume of Selected Track by 1dB inside Cycle"},
 {"velocity_up_10pct","Process Logical Preset","Transform Velocity +10%"},
 {"velocity_down_10pct","Process Logical Preset","Transform Velocity -10%"}
};
constexpr uint32_t commandCount=static_cast<uint32_t>(std::size(allowedCommands));
struct CommandApi { void* mainVt=nullptr; void* apiVt=nullptr; void* itemVt=nullptr; void* location=nullptr; };
CommandApi commandApi{};
bool prepareCommands(const CuHost* h) {
    if(!h->hostVersion || strcmp(h->hostVersion,"16.0.5.174")!=0 || !h->resolve || !h->vtable) return false;
    if(!commandApi.location) {
        commandApi.location=h->resolve("gCommandManager");
        if(!commandApi.location)return false;
        commandApi.mainVt=h->vtable(".?AVGCommandManager@Steinberg@@",0);
        commandApi.apiVt=h->vtable(".?AVGCommandManager@Steinberg@@",0x20);
        commandApi.itemVt=h->vtable(".?AVGCommand@Steinberg@@",0);
    }
    return commandApi.mainVt && commandApi.apiVt && commandApi.itemVt;
}
struct ResolvedCommand {void* self; void* method; void* item;};
bool lookup(const CommandSpec* c,ResolvedCommand* result) noexcept {
    __try {
        auto object=*static_cast<unsigned char**>(commandApi.location);
        if(!object || *reinterpret_cast<void**>(object)!=commandApi.mainVt)return false;
        auto self=object+0x20;
        auto table=*reinterpret_cast<void***>(self);
        if(table!=commandApi.apiVt || !table[3] || !table[5])return false;
        using Find=void* (*)(void*,const char*,const char*);
        void* item=reinterpret_cast<Find>(table[3])(self,c->group,c->name);
        if(!item || *static_cast<void**>(item)!=commandApi.itemVt)return false;
        *result={self,table[5],item};
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
S actions(const CuHost* h) {
    S items;
    if(prepareCommands(h)) for(auto& cmd:allowedCommands) {
        ResolvedCommand rc{};
        if(&cmd!=&allowedCommands[4] && lookup(&cmd,&rc)) append(items,quote(cmd.id));
    }
    return "{\"ok\":true,\"actions\":["+items+"]}";
}
S action(const CuHost* h, const Request& r, const std::optional<Plan>& pendingPlan, S out, const char* folder) {
    if(!prepareCommands(h)||r.slot<1||r.slot>commandCount)return fail("action_unavailable");
    const auto& spec=allowedCommands[r.slot-1]; ResolvedCommand rc{};
    if(!lookup(&spec,&rc))return fail("action_unavailable");
    if(r.slot==1) {
        for(const auto& e:fs::directory_iterator(fs::u8path(folder))) {
            const auto ext=e.path().extension().wstring();
            if(!_wcsicmp(ext.c_str(),L".mid") || !_wcsicmp(ext.c_str(),L".midi"))return fail("existing_midi_preserved");
        }
    } else {
        auto active=h->activeTrack();
        if(!active || token(active)!=r.track)return fail("active_channel_changed");
        CuTrackInfo info{};info.structSize=sizeof info;
        if(!h->trackInfo(active,&info)||!(info.flags&CU_TRACK_SELECTED))return fail("active_channel_changed");
        int count=h->trackList(nullptr,0);
        if(count<=0 || count>50000)return fail("list_changed");
        std::vector<CuTrack> list(count);
        if(h->trackList(list.data(),count)!=count)return fail("list_changed");
        for(auto t:list){
            CuTrackInfo flags{};flags.structSize=sizeof flags;
            if(!h->trackInfo(t,&flags))return fail("list_changed");
            if(t!=active && (flags.flags&CU_TRACK_SELECTED))return fail("multiple_selected_tracks");
        }
        out+=",\"selection_verified\":false,\"active_track_id\":"+tid(active);
        if(r.slot==5) {
            // Edit/Split at Cursor can affect the entire project without
            // a selection. Never expose it on hosts without selection proof.
            return fail("unsafe_selection");
        }
    }
    out+=",\"action\":"+quote(spec.id);
    if(!pendingPlan){
        Plan p; p.req=r; p.label=spec.id; p.source=folder;
        S ticket=issue(p,false);
        if(ticket.empty())return fail("preview_queue_full");
        return out+",\"applied\":false,\"ticket\":"+quote(ticket.c_str())+",\"expires_seconds\":120}";
    }
    if(pendingPlan->source!=folder || pendingPlan->label!=spec.id)return fail("stale_preview");
    if(CU_HOST_HAS_FN(h,undoInProgress)&&h->undoInProgress())return fail("undo_busy");
    using Execute=unsigned long long (*)(void*,void*,int);
    if((int)reinterpret_cast<Execute>(rc.method)(rc.self,rc.item,0)==-1)return fail("action_refused");
    return out+",\"dispatched\":true,\"verified\":false}";
}
