"""Run without a DAW. One isolated test event, no playback or real projects."""
from pathlib import Path
import importlib.util
import json, struct
from tempfile import TemporaryDirectory

spec=importlib.util.spec_from_file_location("local",Path(__file__).resolve().parents[1]/"client"/"local_events.py")
e=importlib.util.module_from_spec(spec);spec.loader.exec_module(e)
def rejected(code,fn,*args):
    try:fn(*args)
    except e.Refused as err:assert str(err)==code,err
    else:raise AssertionError("expected "+code)

def chunk(payload):return b'MTrk'+struct.pack(">I",len(payload))+payload
eot=b'\x00\xff\x2f\x00'
fixture=(b'MThd'+struct.pack(">IHHH",6,1,2,480)+chunk(eot)
    +chunk(b'\x00\xff\x03\x04AGLP'+b'\x00\x90\x40\x40'+e.variable(480)+b'\x40\x00'+eot))
raw,ppq=e.smf(fixture)
assert len(raw)==2 and ppq==480
before=e.events(raw[1])
assert len(e.note_pairs(before)[0])==1
for n in [0,127,128,16383,16384,268435455]:
    assert e.var(e.variable(n),0)==(n,len(e.variable(n)))
rejected("bad_variable_length",e.var,b'\xff\xff\xff\xff',0)
rejected("bad_track_size",e.smf,fixture[:-1])
rejected("bad_status",e.events,b'\0\1\2')
rejected("unsupported_smf",e.smf,fixture[:12]+b'\xff\xff'+fixture[14:])
args=dict(edit='adjust_notes',track_no=2,first=1,last=1,shift_ticks=80,velocity_delta=1,length_delta_ticks=-80)
after=e.transform(fixture,args)
tracks,_=e.smf(after)
assert tracks[0]==raw[0] and e.events(tracks[1])[1][0]==80
assert e.events(tracks[1])[1][1][-1]==before[1][1][-1]+1
rejected("velocity_out_of_range",e.transform,fixture,dict(args,velocity_delta=126))
rejected("invalid_note_time",e.transform,fixture,dict(args,shift_ticks=-1))
rejected("empty_edit",e.transform,fixture,dict(edit='adjust_notes',track_no=2,first=1,last=1))
tech=dict(edit='articulation',instrument='AGLP',technique='palm_mute',track_no=2,note_no=1)
rejected("insufficient_lead",e.transform,fixture,tech)
for model in ('AGLP','AGTC','AGSC'):
    z=e.transform(after,dict(tech,instrument=model))
    revised=e.events(e.smf(z)[0][1])
    assert len(e.note_pairs(revised)[0])==2
    assert e.smf(e.single_track(z,2))==([e.smf(z)[0][1]],480)
    rejected("existing_switch_in_window",e.transform,z,dict(tech,instrument=model))
rejected("not_in_agtc_map",e.transform,after,dict(tech,instrument="AGTC",technique="slide_guitar"))
for kind in ('legato_slide','hammer_pull'):
    rejected("confirm_same_string",e.transform,after,dict(tech,technique=kind))
    rejected("needs_unambiguous_overlapping_destination",e.transform,after,dict(tech,technique=kind,same_string_confirmed=True))
cc=dict(edit='cc_curve',track_no=2,controller=11,channel=1,points=[dict(tick=0,value=20),dict(tick=240,value=80)])
adj=e.transform(fixture,cc)
assert len(e.events(e.smf(adj)[0][1]))>len(before)+2
assert len(e.events(e.smf(e.transform(fixture,dict(cc,controller=64)))[0][1]))==len(before)+2
rejected("unsupported_controller",e.transform,fixture,dict(cc,controller=0))
rejected("bad_point_range",e.transform,fixture,dict(cc,points=cc["points"][::-1]))
with TemporaryDirectory() as d:
    path=Path(d).resolve()
    guard=path/'write-target.txt';target=path/'dev.cpr';target.touch()
    guard.write_text(str(target),encoding="utf8")
    base=path/'test.mid';base.write_bytes(fixture)
    def run(op,opt):return e.local(op,opt,guard,str(path))
    rejected("copy_only",e.local,"summary",{},guard,str(path.parent))
    rejected("invalid_version",run,"summary",{"source":"../outside"})
    result=run('index',{})
    assert set(result)=={"ok","track_count","tracks_with_notes","note_count","ppq","guitar_name_candidates","local_index_created"}
    assert 'AGLP' not in json.dumps(result) and result["guitar_name_candidates"]==[2]
    planned=run('adjust_notes',args);data={'ticket':planned['ticket']}
    base.write_bytes(after)
    rejected("source_changed",run,'commit',data)
    base.write_bytes(fixture)
    version=run('commit',data)
    assert not version['imported_into_cpr'] and (path/version['output']).read_bytes()==after
    assert (path/version['single_track']).read_bytes()==e.single_track(after,2)
    rejected("ticket_missing",run,'commit',data)
    assert base.read_bytes()==fixture
    for op,params in [('articulation',tech),('cc_curve',cc)]:
        planned=run(op,dict(params,source=version['version']))
        r=run("commit",{"ticket":planned["ticket"]})
        assert r["version"]!=version["version"]
    assert (path/version['output']).read_bytes()==after
    assert run('stats',{'track_no':2})["velocity_mean"] is None
    plan=run('archive',{})
    assert base.exists() and not plan['applied']
    archived=run('commit',{'ticket':plan['ticket']})
    assert not base.exists() and (path/archived['output']).read_bytes()==fixture
    assert run('summary',{'source':archived['version']})['track_count']==2
    base.write_bytes(fixture)
    rejected('ticket_missing',run,'commit',{'ticket':plan['ticket']})
    (path/'second.mid').write_bytes(fixture)
    rejected("need_single_local_export",run,"summary",{})
print("Local SMF, unchanged source, reparse, control switches, CC, privacy, single-track output, version chain and refusal tests: PASS")
