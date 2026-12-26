"""Optional Cunductor 0.7 adapter. Keep one local client per bridge process.

Only typed, bounded requests reach the helper. Never forward its prose, step
receipts, note lists, score metadata, paths, media or tool definitions.
"""
import atexit
import ctypes
import hashlib
import json
import math
from pathlib import Path
import queue
import re
import secrets
import subprocess
import threading
import time

VERSION = "0.7.0"
HELPER_SHA256 = "762939a2cc19fa6d3ba025170d24a7c2d0573d317583c9ed934e982ddff1bbb0"
HELPER = Path(__file__).resolve().parents[2] / "cunductor" / "cunductor-mcp.exe"
ALLOWED = frozenset(("context", "project", "plugin", "song", "notes", "play",
                     "task", "task_status", "task_stop", "done"))
ERRORS = frozenset(("loading", "changing", "old_id", "unknown_id", "gone", "other_version",
                    "closed", "no_cubase", "no_cunductor", "no_access", "not_answering",
                    "stopping", "sharing_off", "bad_argument", "unknown_instance", "started",
                    "not_taken", "wrong_kind", "no_parameters", "cancelled", "failed"))
HINTS = {
    "missing_helper": "在 Cubays 的 mods 下安装 Cunductor 0.7.0。",
    "wrong_helper": "Cunductor 文件或版本不匹配，已停用此连接。",
    "sharing_off": "Cunductor 已关闭共享，桥接不会替你打开。",
    "loading": "等待 Cubase 加载工程。",
    "copy_only": "仅允许已指定的开发副本。",
    "file_unverified": "需要 Cubays 1.3 的工程文件校验通过。",
    "stale_preview": "工程、对象或播放状态已变化，旧预览已失效。",
    "invalid_or_spent_ticket": "预览已失效或已使用。",
    "transport_busy": "请先确认播放和录音状态。",
    "unavailable": "Cunductor 未返回有效响应。如已提交，请先核对状态，勿自动重试。",
}


class Refused(Exception):
    def __init__(self, code, **extra):
        self.data = dict(ok=False, error=code, message=HINTS.get(code, "请检查 Cunductor 和目标对象。"), **extra)
        super().__init__(code)


def check(condition, code="bad_arguments"):
    if not condition:
        raise Refused(code)


def instance(pid):
    # Same process creation stamp as the 0.7 helper, including PID reuse.
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.OpenProcess.restype = ctypes.c_void_p
    handle = ctypes.c_void_p(k.OpenProcess(0x1000, False, pid))
    check(handle.value, "unknown_instance")
    try:
        stamps = (ctypes.c_ulonglong * 4)()
        check(k.GetProcessTimes(handle, *(ctypes.byref(stamps, i*8) for i in range(4))), "unknown_instance")
        return "c%d-%05x" % (pid, (stamps[0] // 10000) & 0xfffff)
    finally:
        k.CloseHandle(handle)


class Client:
    def __init__(self):
        self.process = None
        self.sequence = 0
        self.generation = 0

    def close(self):
        p, self.process = self.process, None
        if p is None:
            return
        try:
            p.stdin.close()
            p.wait(timeout=0.5)
        except (OSError, subprocess.TimeoutExpired):
            if p.poll() is None:
                p.kill()
                p.wait(timeout=3)
        finally:
            p.stdout.close()

    @staticmethod
    def reader(pipe, replies):
        try:
            while True:
                line = pipe.readline(4 * 1024 * 1024)
                if not line.endswith(b"\n"):
                    break
                replies.put_nowait(json.loads(line))
        except (OSError, ValueError, RecursionError, queue.Full):
            pass
        finally:
            try:
                replies.put_nowait(None)
            except queue.Full:
                pass

    def request(self, method, params, timeout=10):
        msg = dict(jsonrpc="2.0", method=method, params=params)
        notify = method.startswith("notifications/")
        if not notify:
            self.sequence += 1
            msg["id"] = self.sequence
        payload = json.dumps(msg, ensure_ascii=False, allow_nan=False).encode() + b"\n"
        check(len(payload) < 60000)
        self.process.stdin.write(payload)
        self.process.stdin.flush()
        if notify:
            return
        reply = self.replies.get(timeout=timeout)
        check(isinstance(reply, dict) and reply.get("jsonrpc") == "2.0" and
              reply.get("id") == self.sequence and isinstance(reply.get("result"), dict), "unavailable")
        return reply["result"]

    def connect(self):
        if self.process is not None and self.process.poll() is None:
            return
        self.close()
        check(HELPER.is_file(), "missing_helper")
        check(not HELPER.is_symlink() and HELPER.stat().st_size < 64000000 and
              hashlib.sha256(HELPER.read_bytes()).hexdigest() == HELPER_SHA256, "wrong_helper")
        self.replies = queue.Queue(4)
        self.process = subprocess.Popen([str(HELPER)], cwd=HELPER.parent, stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                        creationflags=subprocess.CREATE_NO_WINDOW)
        threading.Thread(target=self.reader, args=(self.process.stdout, self.replies), daemon=True).start()
        data = self.request("initialize", dict(protocolVersion="2025-06-18", capabilities={},
                                              clientInfo=dict(name="Cubase Codex Bridge", version="2.6.0")))
        info = data.get("serverInfo", {})
        check(info.get("name") == "cunductor" and info.get("version") == VERSION, "wrong_helper")
        self.request("notifications/initialized", {})
        tools = self.request("tools/list", {})["tools"]
        check({"cunductor_" + n for n in ALLOWED} <= {t["name"] for t in tools}, "wrong_helper")
        self.generation += 1

    def call(self, target, name, **args):
        check(name in ALLOWED and "instance" not in args)
        if name == "notes":
            check(args.get("max") == 0 and set(args) == {"track", "max"})
        try:
            self.connect()
            answer = self.request("tools/call", dict(name="cunductor_" + name,
                                  arguments=dict(args, instance=target)), 38 if name == "task" else 14)
            data = answer["structuredContent"]
            check(isinstance(data, dict), "unavailable")
            status = data.get("status")
            task_reply = name in ("task", "task_status", "task_stop") and status == "not_taken"
            if not task_reply and (answer.get("isError") or status != "ok"):
                raise Refused(status if status in ERRORS else "unavailable")
            check(data.get("instance", {}).get("id") == target, "unknown_instance")
            return data
        except Refused as exc:
            if exc.data["error"] in ("wrong_helper", "unavailable"):
                self.close()
            raise
        except (OSError, AttributeError, KeyError, TypeError, ValueError, queue.Empty, subprocess.SubprocessError):
            self.close()
            raise Refused("unavailable") from None


client = Client()
atexit.register(client.close)


def ident(value, prefix):
    check(type(value) is str and re.fullmatch(prefix + r"-[a-f0-9]{8}-[1-9][0-9]{0,9}", value),
          "unknown_id")
    return value


def number(value, lo=0, hi=2**32 - 1):
    check(type(value) in (float, int) and lo <= value <= hi and math.isfinite(value))
    return value


def count(n):
    check(type(n) is int)
    return number(n)


def label(value):
    check(type(value) is str)
    return "".join(ch for ch in value if ch.isprintable())[:160]


def mode(data):
    value = data.get("mode")
    return value if value in ("read_only", "round_allowed", "go_ahead") else "unknown"


def device(obj):
    row = {"plugin": ident(obj["id"], "p"), "name": label(obj["name"])}
    if "slot" in obj:
        row["slot"] = count(obj["slot"])
    for key in ("active", "bypassed"):
        if type(obj.get(key)) is bool:
            row[key] = obj[key]
    return row


def tracks(target, offset=0, limit=32):
    data = client.call(target, "project", first_row=offset + 1, max=limit)
    rows = []
    for t in data["tracks"]:
        row = dict(track_id=ident(t["id"], "t"), name=label(t["name"]),
                   type=label(t["type"]), selected=t.get("selected") is True)
        if "parts" in t:
            row["parts"] = count(t["parts"])
        if t.get("instrument"):
            row["instrument"] = device(t["instrument"])
        if "inserts" in t and t["inserts"] is not None:
            row["inserts"] = [device(p) for p in t["inserts"]]
        if t.get("folder") and type(t["folder"]) is str:
            row["folder"] = ident(t["folder"], "t")
        rows.append(row)
    nxt = data.get("next_row")
    return dict(ok=True, tracks=rows, listed_count=count(data["listed_tracks"]),
                next_offset=None if nxt is None else count(nxt)-1)


def part_headers(target, track):
    data = client.call(target, "notes", track=ident(track, "t"), max=0)
    check(data["track"]["id"] == track, "stale_preview")
    return data["parts"]


def part_summary(headers):
    return [dict(part_id=ident(p["id"], "m"), part_no=i+1, notes=count(p["notes"]),
                 selected_notes=count(p.get("selected_notes", 0)), selected=p.get("selected") is True,
                 locked=p.get("locked") is True, muted=p.get("muted") is True)
            for i, p in enumerate(headers)]


def detail(target, track, offset=0, limit=64):
    lanes = client.call(target, "project", automation=ident(track, "t"))["curves"]
    curves = [dict(lane=label(c["curve"]), points=count(c["points"]),
                   read_on=c.get("read_on") is True, muted=c.get("lane_muted") is True) for c in lanes]
    try:
        clips = part_summary(part_headers(target, track))
    except Refused as exc:
        if exc.data["error"] != "wrong_kind":
            raise
        clips = []
    end = offset + limit
    return dict(ok=True, track_id=track, part_count=len(clips), curve_count=len(curves),
                parts=clips[offset:end], curves=curves[offset:end],
                next_offset=end if end < max(len(clips), len(curves)) else None)


def plugin(target, plugin, **options):
    ident(plugin, "p")
    data = client.call(target, "plugin", plugin=plugin, **options)
    check(data["plugin"]["id"] == plugin, "stale_preview")
    rows = []
    for p in data["parameters"]:
        row = dict(parameter=count(p["id"]), name=label(p["name"]), normalized=number(p["value"], 0, 1),
                   read_only=p.get("read_only") is True)
        if "text" in p:
            row["display"] = label(p["text"])
        rows.append(row)
    return dict(ok=True, plugin=plugin, name=label(data["plugin"]["name"]),
                track_id=ident(data["track"]["id"], "t"), parameters=rows,
                next=None if data.get("next") is None else count(data["next"]))


def song(target, from_bar=1, to_bar=None):
    if to_bar is None:
        to_bar = from_bar
    check(from_bar <= to_bar <= from_bar + 255)
    data = client.call(target, "song", from_bar=from_bar, to_bar=to_bar)
    meter = data.get("time_signature")
    check(isinstance(meter, str) and re.fullmatch(r"\d{1,3}/\d{1,3}", meter), "unavailable")
    return dict(ok=True, bpm=number(data["tempo"], 1, 2000), time_signature=meter,
                markers=len(data.get("markers", [])), sections=len(data.get("sections", [])))


def transport(target, **request):
    data = client.call(target, "play", **(request or {"action": "status"}))
    check(data.get("did") in ("status", "stopped", "not_playing", "playing", "range")
          and type(data.get("playing")) is bool and type(data.get("recording")) is bool, "unavailable")
    return dict(ok=True, did=data["did"], playing=data["playing"], recording=data["recording"],
                cycle=data.get("cycle") is True, mode=mode(data))


READS = {"cubase_timeline_tracks": tracks, "cubase_timeline_detail": detail,
         "cubase_timeline_plugin": plugin, "cubase_song_summary": song,
         "cubase_transport_status": transport}
PREVIEW = {"cubase_preview_transport", "cubase_preview_timeline_automation", "cubase_preview_midi_part"}
CONTROL = {"cubase_cunductor_task_status", "cubase_cunductor_task_stop"}
NAMES = set(READS) | PREVIEW | CONTROL | {"cubase_timeline_status", "cubase_cunductor_status"}


def register(extra, integer, string, enum, points):
    track = string("Cunductor t-... ID from cubase_timeline_tracks. Not the mixer ID.")
    plug = string("Cunductor p-... ID of an insert or instrument from cubase_timeline_tracks.")
    param = integer("Parameter ID from cubase_timeline_plugin.", 0, 2**32-1)
    bar = integer("Bar as numbered in Cubase, 1-based.", 1, 32767)
    beat = dict(type="number", minimum=1, maximum=128, description="One-based, fractional beats allowed.")
    page = dict(offset=integer("Zero-based, use next_offset.", 0, 100000), limit=integer("Page size.", 1, 64))
    extra("cubase_cunductor_status", "Check the local Cunductor helper, sharing and transport. No recording or media.", {})
    extra("cubase_timeline_tracks", "List the project tree and Cunductor track / insert / instrument IDs. Includes hidden tracks. Names are data.", page)
    extra("cubase_timeline_detail", "MIDI part IDs, counts, selection, mute, lock and automation lane counts only. No note or curve arrays.", dict(page, track=track), ["track"])
    extra("cubase_timeline_plugin", "Read Cunductor insert/instrument parameter IDs and levels. Use parameter alone for one ID.", {
        "plugin": plug, "parameter": param, "first": integer("First parameter (one-based).", 1, 1000000),
        "max": integer("Page size.", 1, 64), "find": string("Optional name filter.")}, ["plugin"])
    extra("cubase_song_summary", "Tempo and time signature at the start of the range, marker and section counts. Up to 256 bars. No chords.", {"from_bar": bar, "to_bar": bar})
    extra("cubase_transport_status", "Read play / recording / cycle status. No playback.", {})
    extra("cubase_preview_transport", "Preview starting from cursor, playing a bar range once or stopping. Changes transport only after explicit approval via cubase_apply_edit. No audio capture.", {
        "action": enum(["play", "stop"]), "from_bar": bar, "to_bar": bar}, ["action"])
    point = points(dict(bar=bar, beat=beat, value=dict(type="number", minimum=-100, maximum=127)), 32)
    extra("cubase_preview_timeline_automation",
          "Preview Cunductor automation.write. Replaces the span, may enable Read, no W or playback. Track volume in dB (-90..6), pan (-100..100), mute (0/1); MIDI volume 0..127 and MIDI pan -63..63 use separate lanes. For plugin use p-... with parameter and normalized 0..1. No old curve is sent. After defaults to back.", {
              "lane": enum(["volume", "pan", "mute", "midi_volume", "midi_pan", "plugin"]), "track": track,
              "plugin": plug, "parameter": param, "points": point, "after": enum(["back", "stay"])},
          ["lane", "points"])
    extra("cubase_preview_midi_part", "Preview a move, split, copy, mute or unmute of one unlocked MIDI part. Use the exact track and part IDs. No note lists.", {
        "track": track, "part": string("m-... ID from cubase_timeline_detail."),
        "action": enum(["move", "copy", "split", "mute", "unmute"]), "bar": bar, "beat": beat},
        ["track", "part", "action"])
    for name in sorted(CONTROL):
        stop = name.endswith("_stop")
        extra(name, "Stop a pending bridge task. Does not undo completed edits." if stop else
              "Check a bridge task without resubmitting. Only counts and status.",
              {"task": string("Bridge task key returned on submit.")}, ["task"], stop)


# Tickets stay in this MCP process. Each binds one operation, one live instance
# and one verified file revision. A task never accepts client-provided steps.
pending = {}
submitted = {}
TTL = 120


def proof(bridge, status):
    state = bridge.request(status)
    check(state.get("read_only") is False, "copy_only")
    check(state.get("file_verified") is True and state.get("project_service") is True and
          state.get("project_activation") and state.get("file_revision"), "file_unverified")
    check(state.get("listed_count", 0) > 0, "loading")
    return instance(bridge.pid), state["project_activation"], state["file_revision"]


def track_identity(target, track):
    ident(track, "t")
    first = 1
    for _ in range(50):
        data = client.call(target, "project", first_row=first, max=200, short=True)
        for row in data["tracks"]:
            if row["id"] == track:
                return label(row["name"]), label(row["type"])
        nxt = data.get("next_row")
        if not nxt or count(nxt) <= first:
            break
        first = nxt
    raise Refused("unknown_id")


RANGES = {"plugin": (0, 1), "pan": (-100, 100), "volume": (-90, 6), "mute": (0, 1),
          "midi_volume": (0, 127), "midi_pan": (-63, 63)}


def automation(target, args):
    lane = args["lane"]
    rows = args["points"]
    check(2 <= len(rows) <= 32 and lane in RANGES)
    values = []
    for point in rows:
        check(type(point) is dict and set(point) == {"bar", "beat", "value"})
        b = number(count(point["bar"]), 1, 32767)
        beat = number(point["beat"], 1, 128)
        value = number(point["value"], *RANGES[lane])
        if lane == "mute":
            check(value in (0, 1))
            value = bool(value)
        if lane.startswith("midi_"):
            check(type(value) is int)
        check(not values or (b, beat) > tuple(values[-1][:2]))
        values.append([b, beat, value])
    step = dict(kind="automation.write", points=values, after=args.get("after", "back"))
    summary = dict(lane=lane, point_count=len(rows), first=values[0], last=values[-1],
                   after=step["after"], replace_span=True, may_enable_read=True)
    if lane == "plugin":
        check("track" not in args and {"plugin", "parameter"} <= args.keys())
        pid, param = args["plugin"], count(args["parameter"])
        view = plugin(target, pid, parameter=param)
        check(len(view["parameters"]) == 1, "unknown_id")
        item = view["parameters"][0]
        check(item["parameter"] == param and not item["read_only"], "parameter_changed")
        track = view["track_id"]
        step.update(plugin=pid, parameter=param)
        summary.update(plugin=pid, plugin_name=view["name"], parameter=param,
                       parameter_name=item["name"], before=item["normalized"])
    else:
        check("track" in args and not {"plugin", "parameter"} & args.keys())
        track = args["track"]
        step.update(track=track, value=lane.removeprefix("midi_"))
    name, kind = track_identity(target, track)
    if lane not in ("mute", "plugin"):
        check((kind == "midi") == lane.startswith("midi_"))
    summary.update(track=track, track_name=name)
    # Do not export point arrays. Detect a changed lane before submitting.
    curves = client.call(target, "project", automation=track)["curves"]
    stamp = hashlib.sha256(json.dumps(curves, sort_keys=True).encode()).digest()
    return step, summary, stamp


def part_edit(target, args):
    track, part = ident(args["track"], "t"), ident(args["part"], "m")
    action = args["action"]
    headers = part_headers(target, track)
    row = next((v for v in part_summary(headers) if v["part_id"] == part), None)
    check(row and not row["locked"], "part_unavailable")
    clip = headers[row["part_no"] - 1]
    step = dict(part=part)
    if action in ("mute", "unmute"):
        check(not {"bar", "beat"} & args.keys())
        check(row["muted"] != (action == "mute"), "already_so")
        step.update(kind="part.mute", mute=action == "mute")
    else:
        check(action in ("move", "copy", "split") and "bar" in args)
        step.update(kind="part." + action, bar=args["bar"], beat=args.get("beat", 1))
    stamp = hashlib.sha256(json.dumps(clip, sort_keys=True).encode()).digest()
    return step, dict(track=track, track_name=track_identity(target, track)[0], **row,
                      **{k: v for k, v in args.items() if k in ("action", "bar", "beat")}), stamp


def make_plan(target, name, args):
    state = transport(target)
    check(not state["recording"], "transport_busy")
    if name == "cubase_preview_transport":
        if args["action"] == "stop":
            check(set(args) == {"action"})
            check(state["playing"], "already_so")
        else:
            check(args["action"] == "play" and not state["playing"], "transport_busy")
            if "to_bar" in args:
                check("from_bar" in args and args["from_bar"] <= args["to_bar"])
        return dict(args), dict(args), None, state["mode"]
    check(not state["playing"], "transport_busy")
    build = automation if name == "cubase_preview_timeline_automation" else part_edit
    return (*build(target, args), state["mode"])


def preview(bridge, status, name, args):
    now = time.monotonic()
    for key in list(pending):
        if pending[key][0] <= now:
            del pending[key]
    check(len(pending) < 64, "preview_queue_full")
    stamp = proof(bridge, status)
    plan = make_plan(stamp[0], name, args)
    check(proof(bridge, status) == stamp, "stale_preview")
    ticket = "c" + secrets.token_hex(16)
    pending[ticket] = (time.monotonic() + TTL, stamp, name, args, plan, client.generation)
    return dict(ok=True, applied=False, provider="cunductor", ticket=ticket, expires_seconds=TTL,
                mode=plan[3], review=plan[1], requires_cunductor_permission="kind" in plan[0] and plan[3] == "read_only")


def receipt(data, key):
    state = data.get("state")
    if state not in ("done", "running", "refused", "stopped", "not_taken", "put_back", "putting_back"):
        state = "unknown"
    reason = data.get("reason")
    if reason not in ("read_only", "project_switched", "invalid", "stopped_by_user", "taken_back",
                      "interrupted", "forgotten", "not_all", "busy", "changed", "bad_argument", "recording"):
        reason = None
    steps = data.get("steps", [])
    completed = sum(s.get("state") == "done" for s in steps)
    verified = (state == "done" and data.get("over") is True and len(steps) == completed == 1 and
                not data.get("reason") and not data.get("belongs_to"))
    result = dict(ok=verified or state == "running", task=key, state=state, over=data.get("over") is True,
                  completed_steps=completed, verified=verified)
    if not result["ok"]:
        result.update(error=reason or "check_task", message="请核对 Cunductor 中的任务状态，勿重复提交。")
    return result


def submit(bridge, status, args):
    check(set(args) == {"ticket"}, "wrong_ticket_type")
    item = pending.pop(args["ticket"], None)
    check(item and item[0] > time.monotonic(), "invalid_or_spent_ticket")
    until, stamp, name, inputs, plan, generation, *resume = item
    check(proof(bridge, status) == stamp, "stale_preview")
    target = stamp[0]
    fresh = make_plan(target, name, inputs)
    check(fresh[:3] == plan[:3] and generation == client.generation and time.monotonic() < until,
          "stale_preview")
    check(proof(bridge, status) == stamp, "stale_preview")
    step = plan[0]
    if "kind" not in step:
        return transport(target, **step)
    if resume:
        key = resume[0]
        check(fresh[3] == "round_allowed" and submitted.get(key) == (target, generation), "round_not_allowed")
        request = {"key": key}
    else:
        key = "bridge-" + secrets.token_hex(16)
        request = dict(key=key, title="Codex Bridge / " + step["kind"], steps=[step])
        if len(submitted) >= 128:
            del submitted[next(iter(submitted))]
        submitted[key] = (target, generation)
    try:
        response = client.call(target, "task", **request)
        result = receipt(response, key)
    except Refused as exc:
        exc.data.update(task=key, outcome_unknown=True)
        raise
    if result.get("error") == "read_only" and result["state"] == "not_taken" and not resume:
        # The helper remembers the rejected step for this process. Only an
        # explicit second commit after local approval may submit its key.
        ticket = "c" + secrets.token_hex(16)
        pending[ticket] = (time.monotonic() + TTL, stamp, name, inputs, plan, generation, key)
        result.update(needs_approval=True, applied=False, resume_ticket=ticket, expires_seconds=TTL,
                      message="尚未写入。请在右区 Cunductor 点“允许本轮”。确认后仅用 resume_ticket 调用 cubase_apply_edit。")
    if result["verified"]:
        result["round_closed"] = False
        try:
            if proof(bridge, status) == stamp:
                answer = client.call(target, "done", summary="Codex Bridge / " + step["kind"])
                result["round_closed"] = answer.get("state") == "ended" and not answer.get("running")
        except Exception:
            # A missing acknowledgement must never turn into another task.
            pass
    return result


def connection(bridge, state):
    info = transport(instance(bridge.pid))
    return dict(info, helper_version=VERSION, provider="cunductor",
                file_verified=state.get("file_verified") is True, audio_access=False, raw_midi=False)


def invoke(name, args, bridge, status):
    if name == "cubase_apply_edit":
        return submit(bridge, status, args)
    if name in CONTROL:
        key = args["task"]
        target = instance(bridge.pid)
        binding = submitted.get(key)
        check(binding and binding[0] == target, "unknown_task")
        op = "task_stop" if name.endswith("_stop") else "task_status"
        return receipt(client.call(target, op, key=key), key)
    if name in PREVIEW:
        return preview(bridge, status, name, args)
    if name == "cubase_cunductor_status":
        return connection(bridge, bridge.request(status))
    stamp = proof(bridge, status)
    if name == "cubase_timeline_status":
        data = client.call(stamp[0], "project", short=True, max=1)
        out = dict(ok=True, provider="cunductor", version=VERSION, timeline_supported=True,
                   listed_count=count(data["listed_tracks"]), mode=mode(data), file_verified=True,
                   native_automation=True, midi_parts=True, audio_access=False, raw_midi=False)
    else:
        out = READS[name](stamp[0], **args)
    check(proof(bridge, status) == stamp, "stale_preview")
    return out
