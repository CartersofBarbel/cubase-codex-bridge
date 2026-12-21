# Cubase Bridge 2.5.1 · SDK mixer · Preview

**Local test build.** When R and W are both off, Auto W requests Read and checks it before enabling Write. It leaves pre-existing Read and Write settings under user control. In `cubase_automation_status`, check `read_prepared`, `inactive_at_ms`, `read_at_loss`, `write_at_loss` and `max_tick_gap_ms`. These report observations on the UI thread. If recording activity drops, inspect the lane and the switches. A completed gesture does not prove persistence.

> **Auto W preview.** Save, close, reopen and replay were verified for a 3.1 s insert curve on Cubase 16.0.10.208 and Cubays 1.2.1. A longer take can stop early even with W enabled. Check the result after each take.

**English** · [简体中文](README.md) · [Quick start](https://github.com/CartersofBarbel/cubase-codex-bridge/blob/main/README.en.md)

Independent community mod. Start with `cubase_status`. The SDK build reports `adapter=sdk_only`, `native_commands=false` and `timeline_supported=false`. The 21 MCP tools include availability checks. A designated copy is required for edits. Unavailable native timeline operations are omitted from the MCP list. Keep 2.2 on its original runtime if you need automatic transport or direct event edits.

## Review in Cubase

Open **Cubays → Codex Bridge** in the Lower Zone. Select a mixer channel, then an occupied insert. Bars show normalized values. The readouts use the plug-in's display units. The bars are read-only.

1. Ask Codex to preview a parameter edit or live curve. After target checks the panel opens Preview. Tickets last 120 seconds. Use the arrows to browse pending changes.
2. Select the target track. For a single edit turn W off, press Apply, then Confirm within five seconds. Discard invalidates that ticket. You can also confirm in Codex. Each ticket works once across both surfaces.
3. For a live curve, check the time and values. During playback, click **Auto W** and **Confirm W** if offered. Otherwise arm W before previewing. Keep playing until the gesture ends. **Stop edit** ends the gesture and leaves earlier points in Cubase. Check the lane before saving.

Activity keeps the last eight parameter actions in memory and clears on project change. Local MIDI file actions and Cubase history are separate. The header shows local readiness or recent requests. Click the permission badge to refresh the check.

## Plug-in parameters and Quick Controls

> On the selected track in the project copy, read the threshold of the compressor in insert slot 2. Preview lowering it by 0.5 dB. Show the before and after values in the plug-in’s units and wait for approval.

1. Use `cubase_list_tracks`, `cubase_list_inserts`, and `cubase_list_parameters` to identify the target. Use a track ID for duplicate names. Insert slots start at 1 and parameter indices start at 0. The visible list excludes hidden tracks and children of collapsed folders.
2. For a single adjustment, turn **Write (W)** off. `cubase_preview_parameter` checks the plug-in name, parameter index, and ID. Supply a normalized value from 0 to 1. Check `requested_display` because plug-ins map normalized values to dB, time, and frequency differently.
3. Submit the single-use ticket to `cubase_apply_edit`. Check `actual_display` and `verified`. To restore the previous value, submit the returned `restore_ticket` within 30 minutes. A target or value change can invalidate a ticket.
4. Use `cubase_quick_controls` to inspect assignments and `cubase_preview_quick_control` for an assigned fader, pan control, or send. The bridge leaves empty slots unassigned.

## Timed gestures

1. Preview a continuous, automatable parameter with `cubase_preview_automation`. Supply 2–32 normalized points starting at 0 ms, at least 40 ms apart, up to 30 s. Time starts at the first gesture, independent of project position.
2. Review the target, curve and initial R/W. Obtain approval for the take. Arrange playback separately and confirm it has started. The SDK has no transport control. Leave recording and punch off. Omit `auto_play_write`.
3. If `auto_write_available=true`, call `cubase_apply_edit` once with the preview ticket, `confirm_live_curve=true` and `auto_write=true`. The bridge enables W only if needed. If unavailable or using `cubase_preview_qc_automation`, arm W manually before preview and omit `auto_write`.
4. Poll `cubase_automation_status`. If Auto W reports `write_activity_missing` or `stopped_write_inactive`, stop playback and check for a partial take. Never retry automatically. Cancel with `cubase_stop_automation`. Completion and cancellation both attempt to restore owned changes, W first, then R. An existing W stays on. A manual disarm takes priority. Check the switches yourself if `switches_restored=false`. A device or mapping change requires a new preview.
5. Stop playback separately. `gesture_completed` and `host_write_active_seen` cannot establish that the curve was saved. Verify the lane or reopen the saved copy and replay with R on and W off. `timeline_verified` stays false.

## Local MIDI files

Place one exported MIDI file at the root of the approved copy. Read `cubase_local_midi_summary` and `cubase_local_midi_stats`. Edits produce new files locally. The SDK build does not import these files into the project.

- `cubase_local_midi_index` writes a local table of track numbers, counts, and names in the `本机MIDI编辑` folder inside the project copy. Guitar candidates are identified by name. Confirm the actual instrument before editing.
- To refresh the export, first preview `cubase_preview_midi_archive`. On approval, the bridge moves the single indexed export to the versions folder, verifies its checksum, and returns a version ID. Export again as a separate step.
- `cubase_preview_midi_adjust` uses `first` and `last` to identify a one-based inclusive range of paired notes, including keyswitches. Use `shift_ticks`, `length_delta_ticks`, and `velocity_delta` for relative changes.
- `cubase_preview_midi_cc` takes 2–64 `tick` and `value` pairs. Use the file’s own tick resolution and absolute positions from the start of the file. Track and channel numbers start at 1. Only matching CC events between the endpoints are replaced. Supported controllers are CC 1, 2, 7, 10, 11, 64, 71–74, 91, and 93. CC64 is discrete. Other curves use linear interpolation.
- `cubase_preview_ample` takes `instrument`, `track_no`, `note_no`, and `technique`. See the table below.
- File-edit previews expire after 10 minutes. Archive and native edit previews expire after 2 minutes. Applying a file edit verifies the source and writes two checked outputs, a full version (`v….mid`) and a single track (`v…-track-NNN.mid`). To continue from the new version, pass its `version` as `source`. The default is the top-level export.

## Ample v3 articulations

For `note_no`, count performance notes with MIDI key numbers of 40 or higher, starting at 1. The default lead is 8 ticks. Adjust it with `lead_ticks`. For a latching articulation, the bridge normally tries to restore the previous selection before the next attack. It rejects conflicting keyswitches, insufficient lead time, and notes outside the supported range.

| Articulation | `technique` | Requirements |
| --- | --- | --- |
| Sustain, natural harmonic, palm mute | `sustain`, `harmonic`, `palm_mute` | For simultaneous notes on the same channel, set `whole_attack=true` only when the whole group should change. |
| Slide in or out | `slide_in`, `slide_out` | The switch precedes the attack or the end of the note, respectively. |
| Legato slide, hammer-on or pull-off | `legato_slide`, `hammer_pull` | Target the source note. An overlapping destination note must already exist. Confirm both use the same string before setting `same_string_confirmed=true`. |
| Slide guitar | `slide_guitar` | AGLP and AGSC only. |

The default mappings follow section 2.2 of the Ample Sound AGTC, AGLP, and AGSC v3 Main Panel manuals. With middle C labeled C3, C0–F0 correspond to MIDI keys 24–29. AGLP and AGSC also use F♯0. Check custom mappings, instrument mode, and fingering in the instrument itself.

## Privacy and project protection

- The named pipe accepts connections from the same Windows logon session. The bridge and Python client do not open a network listener, capture audio, or upload MIDI files or raw note streams. During a take, Cubase plays through the current outputs. The calling client can receive project paths, track names, plug-in displays, aggregate results, and your instructions. Keep raw MIDI and screenshots out of chats and public issues.
- Starting Codex outside your project folder can reduce accidental access. Other programs and separately authorized file tools have their own permissions. Personal ChatGPT users can turn off **Improve the model for everyone** in Data Controls. See [Codex data use](https://help.openai.com/en/articles/11369540-using-codex-with-your-chatgpt-plan) and [Data Controls](https://help.openai.com/en/articles/7730893-data-controls-in-chatgpt).
- The write policy is a single absolute CPR path in `%APPDATA%\Cubays\settings\cubays_bridge\write-target.txt`, encoded as UTF-8 without a BOM. The release omits this file. MCP tools cannot change it. Without an approved target, the bridge allows basic read-only queries.
- Cubays reports the project directory. The bridge cannot independently identify the exact open file. Keep **one CPR copy in a dedicated folder**. Extra CPR, BAK, or NPR files at the top level, linked paths, and path mismatches can block writes. Never open another project in that folder.
- To disable writes, stop any active gesture, run `.\Set-WriteTarget.ps1 -ReadOnly` in the extracted Windows package, and check for `read_only=true`. To disable the bridge entirely, turn off Cubase Bridge in Cubays under **Mods**.

## Installation and recovery

Use the scripts in the full bundle. The installer backs up bridge files and leaves CubaysCore.dll in place. Use `Set-WriteTarget.ps1 -ReadOnly` to revoke access. The copy grant is local policy outside the mod directory. After a direct zip update from 2.2 select the copy again.

## Build and test

The default target uses the 1.2.1 SDK. The separate BRIDGE_CLASSIC development build is pinned to 16.0.5.174 and requires trusted internals. Neither its DLL nor the experimental provider is shipped in the SDK package.

```text
cmake -S cubays-timeline -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
build\bridge-test.exe
python -I -B cubays-timeline\tests\test_pipe.py build\bridge-test.exe cubays-timeline\dist\cubays_bridge\cubays_bridge.dll
python -I -B cubays-timeline\tests\test_events.py
python -I -B cubays-timeline\tests\test_timeline.py
```
