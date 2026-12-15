"""Private comparison of bridge MIDI versions. Only the local pipe gets the delta.
All integer times below are project ticks at 480 PPQ, never returned by MCP."""
from collections import Counter,defaultdict
import struct

def compare(e,initial,version,number):
    need=e.need
    base,ppq=e.smf(initial)
    revised,q=e.smf(version)
    i=e.integer(number,1,len(base))-1
    need(len(base)==len(revised) and ppq==q and base[i]!=revised[i],"version_track_mismatch")
    def tick(t):
        n=round(t*480/ppq)
        need(0<=n<=2000000000,"outside_project_clock")
        return n
    def read(raw):
        seq=e.events(raw)
        pairs,bad=e.note_pairs(seq)
        notes=defaultdict(list)
        other=[];cc=[]
        for a,b in pairs:
            t,m=seq[a];end=seq[b][0]
            notes[(m[0]&15,m[1])].append((tick(t),tick(end),m[2]))
        need(2*len(pairs)==sum(msg[0]&240 in (128,144) for _,msg in seq),"unpaired_midi")
        for t,m in seq:
            if m[0]&240==176:cc.append((m[0]&15,m[1],tick(t),m[2]))
            elif m[0]&240 not in (128,144) and m!=b'\xff\x2f\x00':other.append((t,m))
        return notes,Counter(cc),other,bad
    before,controllers,other,ambiguous=read(base[i])
    after,current,retained,bad_after=read(revised[i])
    need(other==retained,"unsupported_metadata_change")
    rows=[];anchors=[];touch=[]
    for ch,key in sorted(set(before)|set(after)):
        a=before[ch,key];b=after[ch,key]
        if key>=40:anchors.extend((ch,key,v,t,end) for t,end,v in a)
        if a==b:continue
        need((ch,key) not in ambiguous|bad_after,"overlapping_same_pitch")
        if len(a)==len(b):
            for (t,end,v),(t2,end2,v2) in zip(a,b):
                if (t,end,v)!=(t2,end2,v2):
                    need(abs(t2-t)<=7680 and abs((end2-t2)-(end-t))<=7680,"edit_range_too_large")
                    rows.append((1,ch,key,v,t,end,v2,t2,end2))
        else:
            need(24<=key<=30 and not (Counter(a)-Counter(b)),"unsupported_note_insert_or_delete")
            for t,end,v in (Counter(b)-Counter(a)).elements():
                need(0<end-t<=120 and 1<=v<=126,"invalid_control")
                rows.append((2,ch,key,v,t,end,0,0,0));touch.append((ch,t))
    for op,diff in ((4,controllers-current),(3,current-controllers)):
        for ch,key,t,v in diff.elements():
            need(key in (1,2,7,10,11,64,71,72,73,74,91,93),"unsupported_controller")
            rows.append((op,ch,key,v,t,t,0,0,0));touch.append((ch,t))
    need(rows and len(rows)<=512,"version_range_too_large_or_empty")
    if touch:
        for ch in sorted(set(x[0] for x in touch)):
            target=min(t for channel,t in touch if channel==ch)
            choices=[a for a in anchors if a[0]==ch]
            need(choices,"no_reference_attack")
            def distance(m):
                return max(m[3]-target,target-m[4],0),abs(m[3]-target)
            rows.insert(0,(0,*min(choices,key=distance),0,0,0))
    need(len(rows)<=512,"version_range_too_large_or_empty")
    return b''.join(struct.pack('<9I',*row) for row in rows)

def from_version(e,guard,active,args):
    base,dest=e.scope(guard,active)
    source=args.get('source','export')
    version=args['version']
    e.need(version!='export' and version!=source,"different_version_required")
    original=e.source_file(base,dest,source).read_bytes()
    edited=e.source_file(base,dest,version).read_bytes()
    return compare(e,original,edited,args["track_no"])
