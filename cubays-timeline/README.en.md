# Cubase Bridge 2.1 · Timeline editing

[简体中文](README.md) · **English** · [Installation and quick start](../README.en.md)

Cubase Bridge runs requests on the Cubase UI thread. The bundled build of CubaysCore 0.16.3 gives the bridge access to the host’s project editing interfaces at startup. No separate VST extension or desktop automation is required.

Open a new Codex CLI session and enter `/mcp`. The `cubays` server should list **29 tools**.

## Check the connection

Start with `cubase_status`. A new installation allows basic queries only. To use the timeline tools, [enable editing for a project copy](../README.en.md#enable-editing-for-one-project-copy), open the copy, and wait for Cubase to finish loading.

> Use only cubays. Check the active project and list the guitar tracks, the number of MIDI parts on each, and their existing automation lanes. Leave playback stopped and make no changes.

Check that `project_dir` points to the copy and `read_only` is `false`. Then call `cubase_timeline_status`.

| Field | Meaning |
| --- | --- |
| `factory`, `transaction` | A value of `1` means the host can create objects or edit transactions, respectively. |
| `new_point`, `new_note`, `new_cc` | A value of `1` means the corresponding host object is available. |
| `clock` | `3` supports bars and ticks. `1` supports ticks. With `0`, use absolute milliseconds for automation. |

## Edit the open project

| Tool | What it does |
| --- | --- |
| `cubase_timeline_tracks` | Lists the project tree, including folders, nested tracks, and some mixer channels. Use `next_offset` to fetch the next page. |
| `cubase_timeline_detail` | Reports automation point counts, MIDI parts, and selection counts. Pass `part_no` to inspect one part. |
| `cubase_preview_timeline_automation` | Previews volume, pan, or mute points at absolute project positions. Playback and Write (W) can stay off. |
| `cubase_preview_live_midi` | Previews changes to the velocity, start position, or duration of existing notes. |
| `cubase_preview_live_ample` | Previews Ample keyswitches for an existing guitar performance. |
| `cubase_preview_live_cc` | Previews a controller curve in one existing MIDI part. |
| `cubase_preview_midi_return` | Compares two local MIDI versions and previews the supported changes in a matching part. |

For `track`, use the timeline ID beginning with a lowercase `l`. This is essential for duplicate names. A unique visible track name or visible track ID beginning with `t` also works. Refresh IDs after reopening a project or reloading the mod. The project tree, visible track list, and Standard MIDI File (SMF) each have their own numbering.

### Preview, apply, and undo

1. A preview leaves the project unchanged. The five preview tools above return a single-use ticket beginning with `y`. It expires after 120 seconds. Check the track, part, number of affected events, and whether points will be replaced.
2. After approval, pass the ticket to `cubase_apply_edit`. The bridge checks the target, tempo and time signature maps, and relevant events again. A successful commit creates one Cubase undo step.
3. For an authorized live test, pass `verify_then_undo=true`. **This performs a real edit**, reads it back, rolls it back, and checks the original data. It requires an existing lane or part. A normal commit can create a lane, but a test could leave an empty lane behind.
4. Check the result. `verified=true` and `applied=true` mean the change is in the open project. `rolled_back=true` means the test or failed verification was rolled back. Use **Ctrl+Z** to undo a committed edit. **Save in Cubase** to persist changes to the CPR file.

Direct timeline edits leave playback, recording and Write alone. They do not import whole tracks or save the project automatically. After a timeout or an uncertain result, inspect the project and undo history before issuing another command. Never retry a write automatically.

### Track automation

> In the project copy, preview pan automation on the target track. Center it at bar 9, move to 0.45 at bar 11, and return to center at bar 13. Check for existing points before applying anything.

Set `lane` to `volume`, `pan`, or `mute`. Every point has a `normalized` value from 0 to 1. Volume represents fader position. Use the plug-in or mixer display for dB. Center pan is `0.5`. Mute accepts only `0` or `1`.

| `time_unit` | Position fields | Reference |
| --- | --- | --- |
| `bars` | `bar`, optional `beat` and `tick` | Project start is bar 1, beat 1, tick 0. Display offsets do not apply. |
| `ticks` | `tick` | Absolute ticks from project start, 480 per quarter note. |
| `ms` | `ms` | Absolute milliseconds from project start. |

- Supply 2–32 points in increasing order, at least 1 ms apart, within 24 hours of project start.
- Beat length follows the time signature denominator. The bridge supports fixed tempo and step changes. For continuous tempo ramps, check the absolute times and use milliseconds. Bar conversion is unavailable when a time signature change falls between bar boundaries.
- `mode=add` preserves existing points and rejects time collisions. `mode=replace` replaces points from the first through the last requested position, including both endpoints. Cubase determines the curve shape.
- If `first_point_after_zero_on_empty_lane` is true, the first value may affect the preceding section. Supply an explicit starting value and a return value when needed.
- The bridge leaves **Read (R)** unchanged. Check R before playback. Verification checks the stored points. Listen separately to judge the result.

### Edit notes and controllers in a MIDI part

> Check which MIDI part is selected on the target track. Preview lowering the selected notes’ velocities by 3 and tell me how many notes would change.

Parts are sorted by start time. `part_no` starts at 1. If you omit it, select exactly one MIDI part on the target track.

- **Notes.** Supply both `first` and `last` for an inclusive range of note numbers in chronological order, starting at 1 and counting keyswitches. Omit both to edit only selected notes in the part. `velocity_delta`, `shift_ticks`, and `length_delta_ticks` are relative changes. The tool rejects out-of-range values and conflicting same-pitch overlaps. It preserves pitch and edits existing performance notes only.
- **Articulations.** If you omit `note_no`, select exactly one performance note. See [Ample v3 articulations](#ample-v3-articulations) for range and fingering requirements.
- **Controllers.** Specify `channel`, `controller`, and 2–32 points with `tick` and `value`. Use absolute project ticks within one part. The default step is 20 ticks. Only the designated controller on that channel is replaced within the inclusive interval. CC64 uses discrete points.

### Apply changes from a local MIDI version

Prefer direct part editing for new changes. If you already edited a local MIDI file with the bridge, use `cubase_preview_midi_return`.

| Argument | Value |
| --- | --- |
| `track_no` | Track number in the original MIDI file. Check the local index first. |
| `version` | The edited full-file version ID returned by the bridge. |
| `track` | The destination track in the open Cubase project. |
| `source` | Defaults to `export`, the single MIDI export in the project folder. You can also supply the previous version used as the base. |
| `part_no` | Optional. Restricts matching to one part. |

The tool accepts bridge version IDs only. It compares files locally and checks original note positions, durations, velocities, channels, and pitches against the open project. The change must match one part unambiguously. One operation can carry up to 512 change and reference records.

The bridge supports existing-note adjustments, Ample keyswitches, and supported CC changes. It rejects ambiguous or cross-part matches, unpaired notes, additions or deletions of performance notes, and unsupported metadata changes. Replacing the original export may prevent an older version from matching.

## Plug-in parameters and Quick Controls

> On the selected track in the project copy, read the threshold of the compressor in insert slot 2. Preview lowering it by 0.5 dB. Show the before and after values in the plug-in’s units and wait for approval.

1. Use `cubase_list_tracks`, `cubase_list_inserts`, and `cubase_list_parameters` to identify the target. Use a track ID for duplicate names. Insert slots start at 1 and parameter indices start at 0. The visible list excludes hidden tracks and children of collapsed folders.
2. For a single adjustment, turn **Write (W)** off. `cubase_preview_parameter` checks the plug-in name, parameter index, and ID. Supply a normalized value from 0 to 1. Check `requested_display` because plug-ins map normalized values to dB, time, and frequency differently.
3. Submit the single-use ticket to `cubase_apply_edit`. Check `actual_display` and `verified`. To restore the previous value, submit the returned `restore_ticket` within 30 minutes. A target or value change can invalidate a ticket.
4. Use `cubase_quick_controls` to inspect assignments and `cubase_preview_quick_control` for an assigned fader, pan control, or send. The bridge leaves empty slots unassigned.

### Real-time automation for plug-ins and Quick Controls

1. **Position and preview.** In the approved copy, leave playback stopped at the start of the move. Use `cubase_list_parameters` to check the slot, plug-in name, parameter index and ID. Choose an automatable, continuous parameter without modulation. Run `cubase_preview_automation` and check `write_enabled`, `read_enabled`, `playing` and `auto_play_write_available`. The preview leaves Write and playback untouched.
2. **Approve the take.** Once the user approves real-time writing and playback, Codex submits the a ticket to `cubase_apply_edit` with both `confirm_live_curve=true` and `auto_play_write=true`. The bridge saves the insert’s W/R settings, enables W if needed, starts playback and waits for Cubase to confirm it. If already playing, it starts the move at the current position and leaves playback running. It never sends Record. It refuses to take over during recording, punch-in, active automation writing on the target, or an unknown transport state. If the transport is unavailable after an update, restart Cubase and show the transport bar.
3. **Check completion.** Poll `cubase_automation_status` through `waiting_for_playback` and `running`. Normal completion is `gesture_completed`. The bridge stops only playback it started and restores the W/R settings it changed. Check `playing` and `switches_restored`. If `transport_known=false` during a transition, check status again shortly. If cleanup failed, inspect the plug-in and transport in Cubase. Never retry the take automatically.
4. **Inspect the curve.** `host_write_active_seen=true` means Cubase reported active writing. With `timeline_verified=false`, individual plug-in lane points remain unverified. Expand the lane and enable R for playback. Use `cubase_stop_automation` to end early and retain existing points. Disabling Write, stopping playback, switching projects or a long UI stall can interrupt the move. End the take before switching projects.

Supply 2–32 points with `ms` and `normalized` values from 0 to 1. Start at 0 ms, leave at least 40 ms between points, and stay within 30 seconds. Linear interpolation runs at roughly 20 ms intervals from gesture start. Transport and scheduling delays prevent sample-accurate or absolute bar placement.

**Manual mode and Quick Controls.** Omit `auto_play_write` to manage W and playback yourself. You still need `confirm_live_curve=true`. For an assigned continuous Quick Control, `cubase_preview_qc_automation` supports manual mode only to avoid arming the entire QC group.

## Commands for the current Cubase selection

> Check the active track. I’ve selected the events in the Project window. Preview moving them one frame to the right and wait for approval.

`cubase_edit_capabilities` lists the commands found in the running host. Use `cubase_preview_event` to preview a command and `cubase_apply_edit` to dispatch it.

Except for MIDI export, select just the active target track. Check the event selection and window focus, then keep them unchanged until you apply the command. This command interface cannot verify exactly which events are selected or detect every selection change within a track. Some commands can affect the entire selected part.

| Task | `action` |
| --- | --- |
| Export MIDI into the project folder | `export_local_midi` |
| Mute, unmute, or move to the cursor | `mute_selection`, `unmute_selection`, `move_selection_to_cursor` |
| Nudge or trim using the current nudge settings | `nudge_left`, `nudge_right`, `trim_start_left`, `trim_start_right`, `trim_end_left`, `trim_end_right` |
| Move or resize by one frame | `shift_left_frame`, `shift_right_frame`, `shorten_frame`, `lengthen_frame` |
| Lower volume automation by 1 dB within the cycle range | `lower_cycle_automation_1db` |
| Apply a velocity preset to selected MIDI | `velocity_up_10pct`, `velocity_down_10pct` |

`dispatched=true` confirms that the bridge sent the command. The active window may still decline it. Check the result in Cubase and use Undo if needed. After a timeout, inspect the project before trying again.

## Local MIDI files and versions

1. Use `export_local_midi` only when the project folder has no top-level MIDI file. For an existing export, call `cubase_local_midi_summary`. Use `cubase_local_midi_stats` for aggregate figures such as mean velocity, simultaneous attacks, and controller counts. MIDI track numbers start at 1 and may include the tempo track.
2. `cubase_local_midi_index` writes a local table of track numbers, counts, and names in the `本机MIDI编辑` folder inside the project copy. Guitar candidates are identified by name. Confirm the actual instrument before editing.
3. To refresh the export, first preview `cubase_preview_midi_archive`. On approval, the bridge moves the single indexed export to the versions folder, verifies its checksum, and returns a version ID. Export again as a separate step.
4. `cubase_preview_midi_adjust` uses `first` and `last` to identify a one-based inclusive range of paired notes, including keyswitches. Use `shift_ticks`, `length_delta_ticks`, and `velocity_delta` for relative changes.
5. `cubase_preview_midi_cc` takes 2–64 `tick` and `value` pairs. Use the file’s own tick resolution and absolute positions from the start of the file. Track and channel numbers start at 1. Only matching CC events between the endpoints are replaced. Supported controllers are CC 1, 2, 7, 10, 11, 64, 71–74, 91, and 93. CC64 is discrete. Other curves use linear interpolation.
6. `cubase_preview_ample` takes `instrument`, `track_no`, `note_no`, and `technique`. See the table below.
7. File-edit previews expire after 10 minutes. Archive and native edit previews expire after 2 minutes. Applying a file edit verifies the source and writes two checked outputs, a full version (`v….mid`) and a single track (`v…-track-NNN.mid`). To continue from the new version, pass its `version` as `source`. The default is the top-level export.

File edits leave the original export and open CPR unchanged. To bring changes into Cubase, use [local version matching](#apply-changes-from-a-local-midi-version). For a manual import, align the single-track file to the original start and tempo, check the MIDI channel and instrument routing, and avoid playing both copies. The single-track file preserves its own events and absolute ticks. It does not add a tempo map from another track.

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

- The named pipe accepts connections from the same Windows logon session. The bridge and Python client do not open a network listener, capture audio, or upload MIDI files or raw note streams. An approved live insert take can start Cubase playback through the current outputs. The calling client can receive project paths, track names, plug-in displays, aggregate results, and your instructions. Keep raw MIDI and screenshots out of chats and public issues.
- Starting Codex outside your project folder can reduce accidental access. Other programs and separately authorized file tools have their own permissions. Personal ChatGPT users can turn off **Improve the model for everyone** in Data Controls. See [Codex data use](https://help.openai.com/en/articles/11369540-using-codex-with-your-chatgpt-plan) and [Data Controls](https://help.openai.com/en/articles/7730893-data-controls-in-chatgpt).
- The write policy is a single absolute CPR path in `%APPDATA%\Cubays\mods\cubays_bridge\write-target.txt`, encoded as UTF-8 without a BOM. The release omits this file. MCP tools cannot change it. Without an approved target, the bridge allows basic read-only queries.
- Cubays reports the project directory. The bridge cannot independently identify the exact open file. Keep **one CPR copy in a dedicated folder**. Extra CPR, BAK, or NPR files at the top level, linked paths, and path mismatches can block writes. Never open another project in that folder.
- To disable writes, stop any active gesture, run `.\Set-WriteTarget.ps1 -ReadOnly` in the extracted Windows package, and check for `read_only=true`. To disable the bridge entirely, turn off Cubase Bridge in Cubays under **Mods**.

## Installation and recovery

Follow the [quick start](../README.en.md) for installation, MCP registration, and rollback. Close Cubase before replacing the runtime. Keep the backup path printed by the installer.

The Windows bundle includes the `cubays_bridge-2.2.0.zip` mod and a matching `CubaysCore.dll` built from [Cubays 0.16.3](https://github.com/Cubays/cubays/tree/a043b70b760e75c113070f00e4de95680ebae162). The runtime obtains the host’s object factory at startup, exposes it on the UI thread, and releases it at shutdown. Cubase application files stay unchanged.

The original Cubays runtime supports basic queries and real-time gestures. Creating timeline events requires the matching runtime. If an update replaces it, recheck `factory` and verify version compatibility before reinstalling.

## Build and test

Tested on Windows x64 with Cubase Pro 16.0.5.174, Cubays 0.16.3, and Python 3.13. The timeline adapter depends on undocumented host interfaces. It checks the exact build and object types before editing.

The Windows implementation draws on [Johann-Peter Hartmann’s cubase-mcp interface notes](https://github.com/johannhartmann/cubase-mcp/blob/main/docs/internals.md). It implements its own object access, type checks, edit scope, version comparison, and readback. The package excludes the upstream MCP server and audio analysis modules.

The source includes the runtime, SDK, and dependency licenses. Open a Visual Studio 2022 x64 Developer Command Prompt with Ninja, CMake 3.21 or later, and Python available. Run these commands from the repository root.

```text
cmake -S cubays-context -B build-runtime -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-runtime --target CubaysCore
cmake -S cubays-timeline -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
build\bridge-test.exe
python -I -B cubays-timeline\tests\test_pipe.py build\bridge-test.exe cubays-timeline\dist\cubays_bridge\cubays_bridge.dll
python -I -B cubays-timeline\tests\test_events.py
python -I -B cubays-timeline\tests\test_timeline.py
```
