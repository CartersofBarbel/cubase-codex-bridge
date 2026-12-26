"""Pass the paths to bridge-test.exe and cubays_bridge.dll. No DAW is used."""
from pathlib import Path
import concurrent.futures
import importlib.util
import json
import subprocess
import sys
import time
from unittest.mock import patch

source=Path(__file__).resolve().parents[1]/"client"/"cubays_mcp.py"
spec=importlib.util.spec_from_file_location("bridge",source)
b=importlib.util.module_from_spec(spec)
spec.loader.exec_module(b)
p=subprocess.Popen([str(Path(sys.argv[1]).resolve()),str(Path(sys.argv[2]).resolve())],
                   stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
try:
    line=p.stdout.readline().decode().strip()
    assert line=="READY",line
    with patch.object(b,"choose_pid",return_value=p.pid):
        def invoke(short,**opts):
            return b.invoke(b.SHORT[short],opts)
        def rpc(method,params):
            q={"jsonrpc":"2.0","id":1,"method":method,"params":params}
            return json.loads(b.compact(b.rpc(q)))
        assert rpc("initialize",{"protocolVersion":"2025-06-18"})["result"]["protocolVersion"]=="2025-06-18"
        offered=rpc("tools/list",{})["result"]["tools"]
        assert len(offered)==21+len(b.cunductor.NAMES)-1 and "cubase_preview_live_midi" not in b.EXPOSED
        assert rpc("tools/call",{"name":"cubase_preview_event","arguments":{}})["error"]["code"]==-32602
        apply_schema=next(t for t in offered if t["name"]=="cubase_apply_edit")["inputSchema"]
        assert apply_schema["properties"]["auto_write"]["type"]=="boolean"
        assert b.invoke("cubase_apply_edit",dict(ticket="a"+"1"*16,auto_write=True))["error"]=="confirm_live_curve_required"
        assert b.invoke("cubase_apply_edit",dict(ticket="e"+"1"*16,auto_write=True))["error"]=="wrong_ticket_type"
        assert b.invoke("cubase_apply_edit",dict(ticket="a"+"1"*16,auto_write=True,auto_play_write=True))["error"]=="auto_write_conflict"
        assert b.invoke("cubase_apply_edit",dict(ticket="a"+"1"*16,confirm_live_curve=True,auto_write=True))["error"]=="invalid_or_spent_ticket"
        assert not {"verify_then_undo","auto_play_write"} & apply_schema["properties"].keys()
        assert rpc("tools/call",{"name":"cubase_apply_edit","arguments":{"auto_play_write":True}})["error"]["code"]==-32602
        assert invoke("status")["adapter"]=="sdk_only" and not invoke("status")["native_commands"]
        assert not invoke("status")["timeline_supported"]
        assert invoke("status")["plugin_identity"]
        assert invoke("status")["canvas"] is False  # truncated test host, IPC still usable
        edit=dict(track="t0000000000000001",slot=1,index=0,param_id=1,expected_plugin="EQ",normalized=.5)
        for plugin,visible in [("EQ",True),("Wrong",False)]:
            staged={"ok":True,"source":plugin,"ticket":"e000000000000000a"}
            with patch.object(b.Bridge,"request",return_value=staged) as calls:
                reply=b.invoke("cubase_preview_parameter",dict(edit))
                assert bool(reply.get("ok"))==visible
                assert calls.call_count==(2 if visible else 1)
                if visible:assert calls.call_args.args==(b.PUBLISH_PREVIEW,10)
                else:assert reply["error"]=="plugin_mismatch"
        assert next(t for t in offered if t["name"]=="cubase_apply_edit")["annotations"]["readOnlyHint"] is False
        assert b.invoke("cubase_timeline_status",{})["error"]=="copy_only"
        assert b.invoke("cubase_timeline_tracks",{})["error"]=="copy_only"
        assert b.invoke("cubase_preview_live_midi",dict(track="t0000000000000001",velocity_delta=1,first=1))["error"]=="bad_arguments"
        assert b.invoke("cubase_preview_timeline_automation",dict(track="t0000000000000001",lane="volume",time_unit="bars",points=[dict(bar=0,normalized=1),dict(bar=1,normalized=.5)]))["error"]=="bad_arguments"
        assert b.invoke("cubase_apply_edit",dict(ticket="e"+"0"*16,verify_then_undo=True))["error"]=="wrong_ticket_type"
        assert rpc("tools/call",{"name":"write"})["error"]["code"]==-32602
        assert invoke("status")["listed_count"]==2
        names=invoke("tracks",query="重名")["tracks"]
        assert len(names)==2 and names[0]["name"]=='重名"轨\n'
        assert invoke("inserts",track=names[0]["name"])["error"]=="ambiguous_track"
        assert invoke("tracks",selected_only=True)["tracks"]==[names[0]]
        assert invoke("tracks",limit=1)["next_offset"]==1
        assert invoke("tracks",offset=1)["tracks"]==[names[1]]
        key=names[1]["track_id"]
        assert invoke("status")["read_only"]
        assert b.invoke("cubase_preview_parameter",dict(track=key,slot=3,expected_plugin="My EQ",index=0,param_id=200,normalized=.5))["error"]=="copy_only"
        assert b.invoke("cubase_preview_event",dict(action="export_local_midi"))["error"]=="copy_only"
        assert b.invoke("cubase_preview_event",dict(action="delete_everything"))["error"]=="bad_arguments"
        assert b.invoke("cubase_local_midi_summary",{})["error"]=="copy_only"
        assert b.invoke("cubase_automation_status",{})["state"]=="idle"
        assert b.invoke("cubase_apply_edit",dict(ticket='a'+'1'*16))["error"]=="confirm_live_curve_required"
        assert b.invoke("cubase_apply_edit",dict(ticket='a'+'1'*16,auto_play_write=True))["error"]=="confirm_live_curve_required"
        assert b.invoke("cubase_apply_edit",dict(ticket='a'+'1'*16,confirm_live_curve=True,auto_play_write=1))["error"]=="bad_arguments"
        for prefix in "eymr":
            assert b.invoke("cubase_apply_edit",dict(ticket=prefix+'1'*16,confirm_live_curve=True,auto_play_write=True))["error"]=="wrong_ticket_type"
        assert b.invoke("cubase_apply_edit",dict(ticket='a'+'1'*16,confirm_live_curve=True,auto_play_write=True))["error"]=="invalid_or_spent_ticket"
        points=[dict(ms=0,normalized=.5),dict(ms=120,normalized=.4)]
        assert b.invoke("cubase_preview_automation",dict(track=key,slot=3,expected_plugin="My EQ",index=0,param_id=200,points=points))["error"]=="copy_only"
        assert b.invoke("cubase_preview_qc_automation",dict(track=key,slot=1,points=points))["error"]=="copy_only"
        assert invoke("inserts",track=key)["inserts"][0]["slot"]==3
        assert invoke("params",track=key,slot=3,offset=33)["parameters"][1]["normalized"] is None
        assert invoke("params",track=key,slot=3,query="gain 34")["parameters"][0]["id"]==234
        assert invoke("params",track=key,slot=3,expected_plugin="other")["error"]=="plugin_mismatch"
        assert invoke("params",track=key,slot=2)["error"]=="empty_slot"
        assert invoke("params",track=key,slot=False)["error"]=="bad_arguments"
        assert invoke("params",slot=3,limit=33)["error"]=="bad_arguments"
        assert invoke("inserts",track="absent")["error"]=="name_not_found"
        assert invoke("inserts",track="t0000000000000001")["error"]=="track_not_listed_or_stale"
        assert invoke("qc",track=key)["error"]=="quick_controls_unavailable"
        try:b.Bridge().request(99)
        except b.Error as e:assert e.data["error"]=="invalid_request"
        else:raise AssertionError("not refused")
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            jobs=[pool.submit(invoke,"status") for _ in range(40)]
            results=[j.result(timeout=8) for j in jobs]
            assert all(r.get("ok") for r in results),[r for r in results if not r["ok"]]
        # Save New Version keeps the same track pointers and project directory.
        p.stdin.write(b"file-change\n");p.stdin.flush()
        assert p.stdout.readline().strip()==b"CHANGED"
        assert invoke("inserts",track=key)["error"]=="track_not_listed_or_stale"
        assert invoke("tracks")["tracks"][1]["track_id"]!=key
        waiting=b.Bridge()._connect()
        time.sleep(0.08)
        p.stdin.write(b"stop\n");p.stdin.flush()
        assert p.wait(timeout=3)==0
        b.win.CloseHandle(waiting)
        print("Fixture, MCP, ambiguity, stale IDs, filter, paging, N/A, validation, 40 concurrent requests and unload with client waiting: PASS")
finally:
    if p.poll() is None:
        p.stdin.close()
        try:p.wait(timeout=4)
        except subprocess.TimeoutExpired:p.kill()
