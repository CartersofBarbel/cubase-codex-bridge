"""Project-object operations. Python only sees names, counts and requested changes.
The one local MIDI comparison never returns its private binary delta via JSON."""
import re
import struct
STATUS,LIST,DETAIL,PREVIEW,APPLY,VERIFY=range(16,22)
NAMES=("cubase_timeline_status","cubase_timeline_tracks","cubase_timeline_detail",
       "cubase_preview_timeline_automation","cubase_preview_live_midi","cubase_preview_live_ample",
       "cubase_preview_live_cc","cubase_preview_midi_return")
def register(extra,integer,string,enum,points,level,ordinal,trackno,version,techniques):
    target=string("Exact unique track name, t... channel id, or l... id from cubase_timeline_tracks. Use the l... id for duplicates.")
    part=integer("Chronological 1-based MIDI part on this track. Omit only if a single part is selected.",1,100000)
    dst={"track":target,"part_no":part}
    extra(NAMES[0],"Live Cubase project tree counts and write-provider capability. No raw notes or audio. clock bit 1 is ticks, bit 2 is bars. Check separate transaction, new_point and new_note flags.",{})
    extra(NAMES[1],"List live track names and session IDs in project tree order, including nested tracks. No MIDI notes. IDs expire on reload.",
          {"offset":integer("Zero-based offset.",0,100000),"limit":integer("Count.",1,128)})
    extra(NAMES[2],"Read actual track lane counts, part numbers, selected part flags, selected note counts. Part numbers start at 1 and are not SMF track numbers. No pitches or note times.",dst,["track"])
    coords={"ms":integer("Milliseconds from project start.",0,86400000),"bar":integer("One-based bar, project start is 1.",1,32767),
            "beat":integer("One-based beat within bar.",1,63),"tick":integer("Absolute in ticks mode or within beat in bars mode. 480 per quarter.",0,2000000000),
            "normalized":level}
    curve=points(coords,32);curve["items"]["required"]=["normalized"]
    extra(NAMES[3],"Preview native automation at absolute project positions, no playback or W. For bars supply bar, optionally beat and tick. For ticks supply tick. For ms supply ms. Volume is fader position, not dB. Pan center 0.5. Mute 0 or 1. Add rejects collisions. Replace removes existing points in the inclusive interval. Review first-point warning before committing.",
          {"track":target,"lane":enum(["volume","pan","mute"]),"time_unit":enum(["bars","ticks","ms"]),"points":curve,"mode":enum(["add","replace"])},
          ["track","lane","time_unit","points"])
    extra(NAMES[4],"Preview moving, resizing or adjusting velocities on existing notes directly inside a live Cubase part. No MIDI file needed. Omit BOTH first and last for selected notes only. Indices count all notes including keyswitches.",
          {**dst,"first":ordinal,"last":ordinal,"velocity_delta":integer("Signed velocity delta.",-126,126),
           "shift_ticks":integer("Signed 480 PPQ ticks.",-7680,7680),"length_delta_ticks":integer("Duration delta at 480 PPQ.",-7680,7680)},["track"])
    extra(NAMES[5],"Preview control keyswitches in a live existing Ample v3 instrument part only. Omit note_no for a single selected performance note. No changes to pitched material. Use only for explicitly requested techniques.",
          {**dst,"note_no":integer("Source attack ordinal among keys >=40.",1,2000000),"instrument":enum(["AGTC","AGLP","AGSC"]),
           "technique":enum(techniques),"lead_ticks":integer("480 PPQ.",1,120),"strength":integer("Switch velocity.",1,126),
           "restore":{"type":"boolean","description":"Restore latching articulation before next attack (default true)."},
           "same_string_confirmed":{"type":"boolean","description":"Required for legato and hammer/pull. User confirms same string."},
           "whole_attack":{"type":"boolean","description":"User intends sustain, harmonic or palm mute for all simultaneous notes of the channel."}},["track","instrument","technique"])
    extra(NAMES[6],"Preview a direct Cubase MIDI controller curve within one existing part. Absolute project ticks, 480 PPQ. Replaces only that CC/channel within the interval.",
          {**dst,"channel":integer("MIDI channel from 1.",1,16),"controller":integer("CC 1, 2, 7, 10, 11, 64, 71-74, 91, 93.",0,119),
           "step_ticks":integer("Interpolation interval.",1,1920),"points":points({"tick":integer("Absolute tick.",0,2000000000),"value":integer("Controller level.",0,127)},32)},["track","channel","controller","points"])
    extra(NAMES[7],"Compare a bridge MIDI version to its base locally. Preview just supported differences in a single matching live part without importing a duplicate track. Original note events must match. Omit part_no for unique automatic match. No raw MIDI output.",
          {"track":target,"part_no":integer("Optional specific live part to match.",1,100000),"track_no":trackno,
           "source":version,"version":string("Edited local v... version ID, not a path.")},["track","track_no","version"])
def invoke(name,a,b,err,e,compare,guard,techniques):
    def check(ok):
        if not ok:raise err("bad_arguments","核对时间单位、点的坐标和数值。")
    def index(x,low,high):
        check(type(x) is int and low<=x<=high)
        return x
    def packet(data):
        buf=bytearray(256)
        for j,(x,y) in enumerate(data):struct.pack_into("<II",buf,8*j,x,y)
        return bytes(buf)
    if name==NAMES[0]:return b.request(STATUS)
    if name==NAMES[1]:return b.request(LIST,0,0,a.get("offset",0),a.get("limit",100))
    target=a['track']
    key=int(target[1:],16) if re.fullmatch("l[0-9a-f]{16}",target) else b.resolve(target)
    part=a.get("part_no",0)
    if name==NAMES[2]:return b.request(DETAIL,key,0,part)
    if name==NAMES[3]:
        kind=["volume","pan","mute"].index(a["lane"])+1
        unit=["ms","ticks","bars"].index(a["time_unit"])
        pts=[]
        for point in a["points"]:
            check(type(point) is dict)
            v=point.get("normalized")
            check(type(v) in (int,float) and 0<=v<=1)
            if unit==2:
                check(set(point)<={"bar","beat","tick","normalized"})
                x=(index(point.get("bar"),1,32767)<<17)|(index(point.get("beat",1),1,63)<<11)|index(point.get("tick",0),0,1919)
            else:
                field="tick" if unit else "ms"
                check(set(point)=={field,"normalized"})
                x=index(point[field],0,2000000000 if unit else 86400000)
            pts.append((x,round(v*1e9)))
        return b.request(PREVIEW,key,kind,unit,len(pts),int(a.get("mode")=="replace"),packet(pts))
    if name==NAMES[4]:
        check(("first" in a)==("last" in a))
        return b.request(PREVIEW,key,4,part,3,0,packet([(a.get("first",0),a.get("last",0)),(126+a.get("velocity_delta",0),7680+a.get("shift_ticks",0)),(7680+a.get("length_delta_ticks",0),0)]))
    if name==NAMES[5]:
        flags=a.get('restore',True)+2*a.get('whole_attack',False)+4*a.get("same_string_confirmed",False)
        return b.request(PREVIEW,key,5,part,3,0,packet([(a.get("note_no",0),['AGTC','AGLP','AGSC'].index(a['instrument'])),(techniques.index(a["technique"])+1,a.get('lead_ticks',8)),(a.get('strength',90),flags)]))
    if name==NAMES[6]:
        packed=a["controller"]|((a["channel"]-1)<<8)|(a.get("step_ticks",20)<<12)
        pts=[]
        for p in a["points"]:
            check(type(p) is dict and set(p)=={"tick","value"})
            pts.append((index(p["tick"],0,2000000000),index(p["value"],0,127)))
        return b.request(PREVIEW,key,6,part,len(pts),packed,packet(pts))
    if name==NAMES[7]:
        state=b.request(1)
        if state.get("read_only",True):raise err("copy_only")
        blob=compare.from_version(e,guard,state["project_dir"],a)
        return b.request(PREVIEW,key,7,part,len(blob)//36,0,blob)
    raise err("unknown_tool")
