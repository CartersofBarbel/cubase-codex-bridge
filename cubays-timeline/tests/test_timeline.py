"""One inert, isolated MIDI test object. No audio, host, export or song needed."""
from pathlib import Path
import importlib.util,struct
path=Path(__file__).resolve().parents[1]/'client'
def load(name):
    spec=importlib.util.spec_from_file_location(name,path/(name+".py"))
    mod=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod
e=load('local_events')
r=load('return_midi')
t=load('timeline')
def fixture(key=64):
    payload=b'\x50\x90'+bytes([key,64])+e.variable(480)+b'\x80'+bytes([key,0])+b'\x00\xff\x2f\x00'
    return struct.pack(">4sIHHH4sI",b"MThd",6,0,1,480,b"MTrk",len(payload))+payload
def refuses(fn):
    try:fn()
    except (e.Refused,ValueError):pass
    else:raise AssertionError("expected refusal")
src=fixture()
refuses(lambda:r.compare(e,src,src,1))
refuses(lambda:r.compare(e,src,fixture(65),1))
a=e.transform(src,dict(track_no=1,edit='adjust_notes',first=1,last=1,shift_ticks=1,length_delta_ticks=-1,velocity_delta=-1))
packed=r.compare(e,src,a,1)
assert len(packed)==36
op,ch,key,v,start,end,v2,start2,end2=struct.unpack('<9I',packed)
assert op==1 and v2==v-1 and start2==start+1 and end2==end
sw=e.transform(src,dict(track_no=1,edit='articulation',instrument='AGLP',note_no=1,technique='palm_mute'))
items=list(struct.iter_unpack('<9I',r.compare(e,src,sw,1)))
assert [x[0] for x in items]==[0,2] and items[1][2]==26
cc=e.transform(src,dict(track_no=1,edit='cc_curve',channel=1,controller=11,points=[dict(tick=100,value=1),dict(tick=110,value=2)]))
assert [x[0] for x in struct.iter_unpack('<9I',r.compare(e,src,cc,1))]==[0,3,3]
assert [x[0] for x in struct.iter_unpack('<9I',r.compare(e,cc,src,1))]==[0,4,4]
class Local:
    def request(self,*args):return args
def simulate(name,**kwargs):
    return t.invoke('cubase_preview_'+name,dict(track='l0000000000000001',**kwargs),Local(),ValueError,e,r,None,list(e.SW))
x=simulate("timeline_automation",lane="volume",time_unit="bars",points=[dict(bar=4,beat=2,normalized=0.4),dict(bar=5,normalized=0.5)])
assert x[:6]==(19,1,1,2,2,0) and struct.unpack_from("<I",x[6])[0]==(4<<17)|(2<<11)
refuses(lambda:simulate("timeline_automation",lane="pan",time_unit="bars",points=[dict(bar=0,normalized=0.5)]))
refuses(lambda:simulate("live_midi",last=1,velocity_delta=1))
assert simulate("live_ample",instrument="AGTC",technique="palm_mute")[:6]==(19,1,5,0,3,0)
refuses(lambda:simulate("live_cc",channel=1,controller=11,points=[dict(tick=True,value=1)]))
print("Timeline encoding, ordinals, single control insertion, CC changes, local file matching and refusal checks PASS")
