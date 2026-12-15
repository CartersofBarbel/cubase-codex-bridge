"""Local-only SMF transforms. No audio inputs. No track names, event times,
pitch sequences, controller streams or MIDI bytes are returned to MCP."""
import collections, hashlib, json, re, secrets, struct, time
from pathlib import Path

class Refused(Exception):pass
def need(ok, why):
    if not ok: raise Refused(why)

def integer(n,lo,hi):
    need(type(n) is int and lo<=n<=hi,"integer_out_of_range")
    return n

def variable(n):
    integer(n,0,0x0fffffff)
    result=[n&127]
    while n>127:
        n>>=7;result.insert(0,128|(n&127))
    return bytes(result)

def var(data,i):
    n=0
    for _ in range(4):
        need(i<len(data),"truncated_smf")
        b=data[i];i+=1;n=(n<<7)|(b&127)
        if b<128:return n,i
    raise Refused("bad_variable_length")

def events(raw):
    i=tick=running=0; seq=[]
    while i<len(raw):
        dt,i=var(raw,i);tick+=dt
        need(i<len(raw),"bad_event")
        b=raw[i]
        if b>=128:i+=1
        else:b=running
        need(128<=b<=255,"bad_status")
        if b==255:
            running=0;start=i;i+=1
            n,i=var(raw,i);i+=n
            msg=bytes([b])+raw[start:i]
        elif b in (240,247):
            running=0;start=i;n,i=var(raw,i);i+=n
            msg=bytes([b])+raw[start:i]
        else:
            need(b<240,"unsupported_system_message")
            running=b;n=1 if (b&240) in (192,208) else 2
            msg=bytes([b])+raw[i:i+n];i+=n
            need(all(v<128 for v in msg[1:]),"bad_channel_data")
        need(i<=len(raw),"truncated_event")
        seq.append([tick,msg])
        if msg.startswith(b'\xff\x2f'):
            need(msg==b'\xff\x2f\x00' and i==len(raw),"bad_end_of_track");break
        need(len(seq)<2000000,"track_too_large")
    need(seq and seq[-1][1]==b'\xff\x2f\x00',"missing_end_of_track")
    return seq

def smf(data):
    need(data[:4]==b'MThd' and len(data)>14,"not_smf")
    h,fmt,nt,ppq=struct.unpack_from(">IHHH",data,4)
    need(h==6 and fmt in (0,1) and 0<nt<=4096 and (fmt or nt==1) and 0<ppq<32768,"unsupported_smf")
    pos=14;tracks=[]
    for _ in range(nt):
        need(data[pos:pos+4]==b'MTrk' and pos+8<=len(data),"missing_track")
        n=struct.unpack_from(">I",data,pos+4)[0];pos+=8
        need(0<n<=len(data)-pos,"bad_track_size")
        tracks.append(data[pos:pos+n]);pos+=n
    need(pos==len(data),"unexpected_chunks")
    return tracks,ppq

def note_pairs(seq):
    on=collections.defaultdict(collections.deque);out=[];bad=set()
    for j,(t,m) in enumerate(seq):
        typ=m[0]&240
        if typ not in (128,144):continue
        key=(m[0]&15,m[1])
        if typ==144 and m[2]:
            if on[key]:bad.add(key)
            on[key].append(j)
        elif on[key]:
            a=on[key].popleft()
            if seq[a][0]<t:out.append((a,j))
    return sorted(out),bad

def title(seq):
    for _,m in seq:
        if m[:2]==b'\xff\x03':
            _,off=var(m,2);raw=m[off:]
            for code in ("utf-8-sig","gb18030","latin1"):
                try:return ''.join(c for c in raw.decode(code) if c.isprintable())[:180]
                except UnicodeError:pass
    return ""

# Ample Sound v3 main panel manuals, section 2.2. MIDI 60 = C3.
# These values are articulation selectors only, never pitched phrase content.
SW={"sustain":24,"harmonic":25,"palm_mute":26,"slide_in":27,"slide_out":27,
    "legato_slide":28,"hammer_pull":29,"slide_guitar":30}
def guitar(seq,pairs,params,bad):
    model=params["instrument"];kind=params["technique"]
    need(model in ("AGLP","AGSC","AGTC") and kind in SW,"unknown_ample_mapping")
    need(kind!="slide_guitar" or model!="AGTC","not_in_agtc_map")
    lead=integer(params.get("lead_ticks",8),1,120)
    group=[ab for ab in pairs if seq[ab[0]][1][1]>=40]
    j=integer(params["note_no"],1,len(group))-1
    a,z=group[j];begin,note=seq[a];end=seq[z][0];ch=note[0]&15;pitch=note[1]
    lo,hi=40,85 if model=="AGTC" else 86
    if kind=="harmonic":lo,hi=(40 if model=="AGLP" else 52),83
    if kind in ("slide_in","slide_out","slide_guitar"):lo=42
    if kind=="legato_slide":lo=41
    need(lo<=pitch<=hi and (ch,pitch) not in bad,"outside_mapping_or_overlapping_note")
    channel_group=[(x,y) for x,y in group if seq[x][1][0]==144+ch]
    attacks=[seq[x][1] for x,y in channel_group if seq[x][0]==begin]
    if len(attacks)>1:
        need(params.get("whole_attack") is True and kind in ("sustain","harmonic","palm_mute"),
             "multiple_attacks_at_target")
        need(all(lo<=m[1]<=hi and (ch,m[1]) not in bad for m in attacks),"outside_mapping_or_overlapping_note")
    if kind in ("sustain","harmonic"):
        need(all(m[2]!=127 for m in attacks),"velocity_triggers_alternate_technique")
    is_legato=kind in ("legato_slide","hammer_pull")
    if is_legato:
        # Ample v3 2.2.6 / 2.2.7: switch BEFORE the source attack.
        need(params.get("same_string_confirmed") is True,"confirm_same_string")
        dest=[(x,y) for x,y in channel_group if begin<seq[x][0]<end]
        need(len(dest)==1 and not any(seq[x][0]<begin<seq[y][0] for x,y in channel_group),
             "needs_unambiguous_overlapping_destination")
        dx,dy=dest[0];destination=seq[dx][1][1]
        need(destination!=pitch and lo<=destination<=hi and (ch,destination) not in bad,
             "invalid_legato_destination")
    start=begin-lead if kind!="slide_out" else end-lead
    need(start>=0 and (kind!="slide_out" or start>begin),"insufficient_lead")
    boundary=end if kind=="slide_out" else begin
    need(not any(start<=seq[x][0]<boundary and (seq[x][1][0]&15)==ch for x,y in group if x!=a),
         "other_note_in_lead_window")
    switches=[(t,m[1]) for t,m in seq if m[0]==144+ch and m[2] and 24<=m[1]<=30]
    need(not any(start<=t<=boundary for t,_ in switches),"existing_switch_in_window")
    if is_legato:
        need(not any(begin<t<=seq[dx][0] for t,_ in switches),"existing_switch_in_window")
    if kind in ("slide_in","slide_out"):
        need(not any(seq[x][0]<=start<seq[y][0] for x,y in channel_group if x!=a),
             "ambiguous_slide")
    need(not any(seq[x][0]<start<seq[y][0] and seq[x][1][0]==144+ch and 24<=seq[x][1][1]<=30 for x,y in pairs),"held_keyswitch")
    previous=next((key for t,key in reversed(switches) if t<start),24)
    strength=integer(params.get("strength",90),1,126)
    def add_switch(t,stop,key):
        need(0<=t<stop,"switch_timing")
        seq.extend([[t,bytes((144+ch,key,strength))],[stop,bytes((128+ch,key,0))]])
    add_switch(start,min(boundary,start+max(1,lead//2)),SW[kind])
    if params.get("restore",True) and not is_legato and kind not in ("slide_in","slide_out"):
        # Return to the preceding latching selector, before the next attack.
        need(previous not in (27,28,29),"prior_switch_is_momentary")
        upcoming=[seq[x][0] for x,y in group if seq[x][0]>begin and seq[x][1][0]==144+ch]
        if upcoming:
            nxt=min(upcoming)
            if not any(begin<t<=nxt for t,_ in switches):
                reset=max(begin+1,nxt-lead)
                need(reset<nxt,"no_restore_window")
                add_switch(reset,min(nxt,reset+max(1,lead//2)),previous)
    return len(attacks)

def transform(data,params,details=None):
    tracks,ppq=smf(data);i=integer(params["track_no"],1,len(tracks))-1
    seq=events(tracks[i]);eot=seq.pop()
    pairs,bad=note_pairs(seq)
    op=params["edit"]
    if op=="articulation":
        count=guitar(seq,pairs,params,bad)
        if details is not None:details["affected_attack_size"]=count
    elif op=="cc_curve":
        cc=integer(params["controller"],0,119)
        need(cc in (1,2,7,10,11,64,71,72,73,74,91,93),"unsupported_controller")
        ch=integer(params["channel"],1,16)-1
        need(any(seq[x][1][0]==144+ch for x,y in pairs),"no_notes_on_channel")
        pts=params["points"];need(type(pts) is list and 2<=len(pts)<=64,"point_count")
        step=integer(params.get("step_ticks",max(1,ppq//24)),1,ppq*4)
        cur=[]
        for p in pts:
            need(type(p) is dict and set(p)=={"tick","value"},"bad_point")
            t=integer(p["tick"],0,eot[0]);v=integer(p["value"],0,127)
            if cur:
                last,level=cur[-1]
                need(last<t and (t-last)//step+len(cur)<12000,"bad_point_range")
                if cc!=64:
                    for k in range(last+step,t,step):
                        x=round(level+(v-level)*(k-last)/(t-last))
                        if x!=cur[-1][1]:cur.append((k,x))
            cur.append((t,v))
        old=len(seq)
        seq=[r for r in seq if not (r[1][:2]==bytes([176+ch,cc]) and cur[0][0]<=r[0]<=cur[-1][0])]
        if details is not None:details.update(replaced_cc_count=old-len(seq),written_cc_count=len(cur))
        seq.extend([t,bytes([176+ch,cc,v])] for t,v in cur)
    elif op=="adjust_notes":
        # Select existing notes by ordinal, never synthesize or repitch them.
        a=integer(params["first"],1,len(pairs))-1
        b=integer(params["last"],a+1,len(pairs))
        if details is not None:details["affected_note_count"]=b-a
        shift=integer(params.get("shift_ticks",0),-ppq*16,ppq*16)
        length=integer(params.get("length_delta_ticks",0),-ppq*16,ppq*16)
        level=integer(params.get("velocity_delta",0),-126,126)
        need(shift or length or level,"empty_edit")
        touched=set()
        for x,y in pairs[a:b]:
            m=seq[x][1];key=(m[0]&15,m[1])
            need(key not in bad,"overlapping_same_pitch")
            need(seq[x][0]+shift>=0 and seq[y][0]+length>seq[x][0],"invalid_note_time")
            need(1<=m[2]+level<=127,"velocity_out_of_range")
            seq[x][0]+=shift;seq[y][0]+=shift+length
            seq[x][1]=bytes((m[0],m[1],m[2]+level))
            touched.add(key)
        ends={}
        for x,y in sorted(pairs,key=lambda pair:seq[pair[0]][0]):
            key=seq[x][1][0]&15,seq[x][1][1]
            if key not in touched:continue
            need(seq[x][0]>=ends.get(key,-1),"would_overlap_same_pitch")
            ends[key]=seq[y][0]
    else:raise Refused("unsupported_edit")
    seq.sort(key=lambda row:row[0])
    eot[0]=max(eot[0],seq[-1][0]);seq.append(eot)
    encoded=bytearray();prev=0
    for tick,msg in seq:
        encoded.extend(variable(tick-prev));encoded.extend(msg);prev=tick
    check=events(bytes(encoded));need(check==seq,"roundtrip_failed")
    after,bad_after=note_pairs(check)
    need(not (bad_after-bad),"ambiguous_note_pair")
    if op=="articulation":
        clean=lambda s:[r for r in s if not ((r[1][0]&240) in (128,144) and 24<=r[1][1]<=30)]
        need(clean(events(tracks[i]))==clean(check),"non_control_event_changed")
    elif op=="adjust_notes":need(len(after)==len(pairs),"pairing_changed")
    tracks[i]=bytes(encoded)
    result=data[:14]+b''.join(b'MTrk'+struct.pack(">I",len(t))+t for t in tracks)
    need(smf(result)[0]==tracks and result!=data,"no_change")
    return result

def scope(guard,active):
    if not guard.is_file():raise Refused("copy_only")
    target=Path(guard.read_text(encoding="utf8").strip())
    base=target.parent
    need(target.is_file() and target.suffix.casefold()==".cpr" and str(base).casefold()==str(active).casefold(),"copy_only")
    need(base.resolve()==base and target.resolve()==target and target.stat().st_nlink==1,"unsafe_path")
    need(sum(1 for x in base.iterdir() if x.suffix.lower() in (".cpr",".bak",".npr"))==1,"copy_only")
    dest=base/"本机MIDI编辑"
    dest.mkdir(exist_ok=True)
    need(dest.resolve()==dest and not dest.is_symlink(),"unsafe_output")
    return base,dest

def source_file(base,dest,source):
    if source=="export":
        found=[f for f in base.iterdir() if f.is_file() and f.suffix.casefold() in (".mid",".midi")]
        need(len(found)==1,"need_single_local_export")
        file=found[0]
    else:
        need(bool(re.fullmatch(r'v[0-9a-f]{16}',source)),"invalid_version")
        file=dest/(source+".mid")
    need(file.is_file() and not file.is_symlink() and file.resolve()==file and file.stat().st_nlink==1 and file.stat().st_size<=64*1024*1024,"bad_input")
    return file

def single_track(data,number):
    """Absolute ticks are preserved. No other tracks or tempo map are merged."""
    tracks,ppq=smf(data)
    raw=tracks[integer(number,1,len(tracks))-1]
    header=struct.pack(">4sIHHH4sI",b'MThd',6,0,1,ppq,b'MTrk',len(raw))
    result=header+raw
    need(smf(result)==([raw],ppq),"clip_verification_failed")
    return result

def summary(data,dest,write_index=False):
    tracks,ppq=smf(data)
    rows=[];note_tracks=0;total=0;guitar_candidates=[]
    for i,raw in enumerate(tracks,1):
        seq=events(raw);pairs,_=note_pairs(seq);name=title(seq)
        if pairs:
            note_tracks+=1;total+=len(pairs)
            if re.search(r'AGTC|AGLP|AGSC|guit|gtr|吉他|电吉|木吉',name,re.I):guitar_candidates.append(i)
        if write_index:
            rows.append(f"{i:03d}   {len(pairs):6d}   {name}")
    if write_index:
        # Local text only: never log this list through stdio.
        text="轨道号   音符数   本地名称\n"+"\n".join(rows)+"\n"
        path=dest/("轨道索引-"+hashlib.sha256(data).hexdigest()[:12]+".txt")
        if not path.exists():
            with path.open("x",encoding="utf-8-sig") as file:file.write(text)
    return {"ok":True,"track_count":len(tracks),"tracks_with_notes":note_tracks,"note_count":total,
            "ppq":ppq,"guitar_name_candidates":guitar_candidates,"local_index_created":write_index}

def stats(data,number):
    tracks,_=smf(data)
    seq=events(tracks[integer(number,1,len(tracks))-1])
    pairs,bad=note_pairs(seq)
    counts=collections.Counter((seq[a][0],seq[a][1][0]&15) for a,b in pairs)
    velocities=[seq[a][1][2] for a,b in pairs]
    # No time series, track name, pitch values or MIDI messages leave this process.
    return {"ok":True,"track_no":number,"paired_notes":len(pairs),
            "multi_note_attacks":sum(n>1 for n in counts.values()),
            "overlapping_pitch_groups":len(bad),
            "cc_count":sum((m[0]&240)==176 for _,m in seq),
            "velocity_mean":round(sum(velocities)/len(velocities),1) if len(velocities)>=5 else None,
            "full_velocity_count":velocities.count(127)}

def archive(guard,active,ticket=None):
    """Separate opt-in archive. Move one verified, indexed export without replacing a file."""
    base,dest=scope(guard,active)
    src=source_file(base,dest,"export")
    data=src.read_bytes()
    fingerprint=hashlib.sha256(data).hexdigest()
    index=dest/("轨道索引-"+fingerprint[:12]+".txt")
    need(index.is_file() and index.resolve()==index,"index_export_first")
    summary(data,dest)
    if ticket is None:
        ticket="r"+secrets.token_hex(16)
        plan={"from":fingerprint,"expiry":time.time()+120,"filename":src.name}
        with (dest/(ticket+".pending")).open("x",encoding="utf8") as f:json.dump(plan,f)
        return {"ok":True,"ticket":ticket,"applied":False,"edit":"archive_export","expires_seconds":120,
                "moves_current_export":True,"new_export_started":False}
    need(re.fullmatch(r'r[a-f0-9]{32}',ticket),"invalid_ticket")
    meta=dest/(ticket+".pending")
    need(meta.is_file() and meta.resolve()==meta and meta.stat().st_nlink==1 and meta.stat().st_size<4096,"ticket_missing")
    plan=json.loads(meta.read_text(encoding='utf8'))
    need(time.time()<plan["expiry"],"ticket_expired")
    need(plan["from"]==fingerprint and plan["filename"]==src.name,"source_changed")
    version="v"+secrets.token_hex(8)
    out=dest/(version+".mid")
    need(not out.exists() and not out.is_symlink(),"version_collision")
    consumed=meta.with_suffix(".consumed")
    meta.rename(consumed)
    src.rename(out)
    need(hashlib.sha256(out.read_bytes()).hexdigest()==fingerprint,"archive_verify_required")
    consumed.unlink()
    return {"ok":True,"edit":"archive_export","applied":True,"version":version,
            "output":"本机MIDI编辑/"+out.name,"new_export_started":False}

def local(name,args,guard,active):
    if name=="archive":return archive(guard,active)
    if name=="commit" and args["ticket"].startswith("r"):return archive(guard,active,args["ticket"])
    base,dest=scope(guard,active)
    if name=="commit":
        ticket=args["ticket"]
        need(re.fullmatch(r'm[a-f0-9]{32}',ticket),"invalid_ticket")
        meta=dest/(ticket+".pending")
        need(meta.is_file() and meta.resolve()==meta and meta.stat().st_nlink==1 and meta.stat().st_size<32768,"ticket_missing")
        plan=json.loads(meta.read_text(encoding="utf8"))
        need(time.time()<plan["expiry"],"ticket_expired")
        args=plan["args"]
    src=source_file(base,dest,args.get("source","export"))
    data=src.read_bytes()
    if name=="stats":return stats(data,args["track_no"])
    if name in ("index","summary"):
        return summary(data,dest,name=="index")
    fingerprint=hashlib.sha256(data).hexdigest()
    if name=="commit":need(fingerprint==plan["from"],"source_changed")
    details={}
    after=transform(data,args,details);digest=hashlib.sha256(after).hexdigest()
    if name=="commit":
        need(plan["to"]==digest,"preview_changed")
        clip=single_track(after,args["track_no"])
        # The claim is atomic on Windows. Two invocations cannot consume the same plan.
        consumed=meta.with_suffix(".consumed")
        meta.rename(consumed)
        version="v"+secrets.token_hex(8)
        out=dest/(version+".mid")
        part=dest/(version+f"-track-{args['track_no']:03d}.mid")
        with out.open('xb') as file:file.write(after)
        need(hashlib.sha256(out.read_bytes()).hexdigest()==digest,"file_verification_failed")
        with part.open('xb') as file:file.write(clip)
        need(part.read_bytes()==clip,"clip_verification_failed")
        consumed.unlink()
        return {"ok":True,"edit":args["edit"],"applied":True,"version":version,"output":"本机MIDI编辑/"+out.name,
                "single_track":"本机MIDI编辑/"+part.name,"original_preserved":True,"imported_into_cpr":False}
    ticket="m"+secrets.token_hex(16)
    plan={"args":args,"from":fingerprint,"to":digest,"expiry":time.time()+600}
    with (dest/(ticket+".pending")).open("x",encoding="utf8") as f:json.dump(plan,f)
    return {"ok":True,"applied":False,"ticket":ticket,"expires_seconds":600,"edit":args["edit"],"track_no":args["track_no"],
            "destination":"local_new_midi_version","imported_into_cpr":False,**details}
