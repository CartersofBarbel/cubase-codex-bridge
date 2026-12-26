"""Exercise the actual MCP dispatcher with synthetic, deliberately noisy replies."""
import importlib.util
import json
from pathlib import Path
from unittest.mock import patch

source = Path(__file__).resolve().parents[1]/"client"/"cubays_mcp.py"
spec = importlib.util.spec_from_file_location("bridge", source)
b = importlib.util.module_from_spec(spec)
spec.loader.exec_module(b)
c = b.cunductor
track, part, plugin = "t-0123abcd-1", "m-0123abcd-2", "p-0123abcd-3"
secret = "PRIVATE-SCORE-DATA"


class Bridge:
    pid = 111
    revision = 5
    matched = True

    def __init__(self, pid=None):
        pass

    def request(self, op):
        assert op == b.STATUS
        return dict(ok=True, project_service=True, file_verified=self.matched, project_activation=1,
                    file_revision=self.revision, read_only=False, listed_count=1)


class Helper:
    generation = 1
    mode = "read_only"
    calls = []
    position = 2
    recording = False
    failure = False

    def call(self, instance, tool, **args):
        assert instance == "host-111" and tool in c.ALLOWED
        self.calls.append((tool, args))
        row = {"id": track, "name": "Track", "type": "instrument"}
        out = dict(status="ok", message=secret, project_name=secret, mode=self.mode)
        if tool == "play":
            out.update(did="status" if args["action"] == "status" else "playing",
                       playing=args["action"] == "play", recording=self.recording, cycle=False, cursor=[secret])
        elif tool == "project":
            row.update(inserts=[dict(id=plugin, name="Gain", slot=1, raw=secret)])
            out.update(tracks=[row], listed_tracks=1, curves=[dict(curve="volume", points=1, list=[secret])])
        elif tool == "song":
            out.update(tempo=120, time_signature="4/4", chords=[secret])
        elif tool == "plugin":
            out.update(track=row, plugin=dict(id=plugin, name="Gain"),
                       parameters=[dict(id=12, name="fader", value=0.4, scale=secret)])
        elif tool == "notes":
            assert args == {"track": track, "max": 0}
            out.update(track=row, parts=[dict(id=part, name=secret, start=[self.position, 1], notes=2,
                                              list=[secret], highest=secret, lowest=secret)])
        elif tool == "task":
            assert args["key"].startswith("bridge-")
            if self.failure:
                raise c.Refused("unavailable")
            if self.mode == "read_only":
                assert len(args["steps"]) == 1 and args["steps"][0]["kind"] in ("automation.write", "part.copy")
                out.update(status="not_taken", state="not_taken", reason="read_only", over=True)
            else:
                assert list(args) == ["key"]
                out.update(state="done", over=True, steps=[dict(state="done", old_curve=secret)])
        elif tool == "task_status":
            out.update(state="stopped", over=True, reason="stopped_by_user", steps=[dict(state="unknown")])
        elif tool == "done":
            out.update(state="ended")
        else:
            raise AssertionError(tool)
        return out


def invoke(name, expected=True, **args):
    msg = b.rpc(dict(jsonrpc="2.0", id=1, method="tools/call",
                     params=dict(name="cubase_"+name, arguments=args)))
    assert secret not in json.dumps(msg), name
    reply = json.loads(msg["result"]["content"][0]["text"])
    assert reply["ok"] is expected and msg["result"]["isError"] is not expected, (name, reply)
    return reply


helper = Helper()
with patch.object(b, "Bridge", Bridge), patch.object(c, "instance", lambda pid: "host-"+str(pid)), patch.object(c, "client", helper):
    assert not {"audio", "listen", "hear", "show", "find"} & c.ALLOWED
    assert len(b.EXPOSED) == len(b.TOOLS) == 32
    invoke("cunductor_status")
    invoke("timeline_status")
    invoke("timeline_tracks")
    invoke("timeline_plugin", plugin=plugin)
    invoke("song_summary")
    invoke("timeline_detail", track=track)
    assert not any(n == "task" for n, a in helper.calls)
    pts = [{"bar": 1, "beat": 1, "value": 0.2}, {"bar": 2, "beat": 1, "value": 0.5}]
    args = dict(plugin=plugin, parameter=12, lane="plugin", points=pts)
    for wrong in [pts[::-1], pts[:1], [pts[0], dict(pts[1], value=True)],
                  [pts[0], dict(pts[1], value=1.01)], [pts[0], dict(pts[1], kind="command.run")]]:
        invoke("preview_timeline_automation", False, **dict(args, points=wrong))
    invoke("preview_timeline_automation", False, **dict(args, track=track))
    invoke("preview_timeline_automation", False, track=track, lane="midi_volume", points=pts)
    arm = invoke("preview_timeline_automation", **args)
    assert arm["requires_cunductor_permission"] and not any(n == "task" for n, a in helper.calls)
    rejected = invoke("apply_edit", False, ticket=arm["ticket"])
    assert rejected["needs_approval"] and not rejected["applied"]
    helper.mode = "round_allowed"
    accepted = invoke("apply_edit", ticket=rejected["resume_ticket"])
    assert accepted["verified"] and accepted["round_closed"] and accepted["task"] == rejected["task"]
    assert [a["key"] for n, a in helper.calls if n == "task"] == [accepted["task"]]*2
    invoke("apply_edit", False, ticket=rejected["resume_ticket"])
    invoke("apply_edit", False, ticket=arm["ticket"])
    invoke("cunductor_task_status", False, task=accepted["task"])
    invoke("cunductor_task_stop", False, task="unrelated")
    arm = invoke("preview_timeline_automation", lane="pan", track=track, points=pts)
    Bridge.revision += 1
    assert invoke("apply_edit", False, ticket=arm["ticket"])["error"] == "stale_preview"
    arm = invoke("preview_midi_part", action="copy", track=track, part=part, bar=4)
    helper.position += 1
    assert invoke("apply_edit", False, ticket=arm["ticket"])["error"] == "stale_preview"
    Bridge.matched = False
    invoke("preview_transport", False, action="play")
    Bridge.matched = True
    helper.recording = True
    invoke("preview_transport", False, action="play")
    helper.recording = False
    arm = invoke("preview_transport", action="play", from_bar=1, to_bar=4)
    assert invoke("apply_edit", ticket=arm["ticket"])["playing"]
    arm = invoke("preview_transport", action="play")
    with patch.object(c.time, "monotonic", return_value=c.time.monotonic()+150):
        invoke("apply_edit", False, ticket=arm["ticket"])
    arm = invoke("preview_timeline_automation", **args)
    helper.failure = True
    uncertain = invoke("apply_edit", False, ticket=arm["ticket"])
    assert uncertain["outcome_unknown"] and uncertain["task"].startswith("bridge-")
    invoke("apply_edit", False, ticket=arm["ticket"])
    assert sum(n == "task" for n, a in helper.calls) == 3

print("Cunductor dispatch, privacy, local round, expiry, stale target and no-retry checks PASS")
