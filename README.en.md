# Cubase Codex Bridge 2.6.0 · Preview

[简体中文](README.md) · **English** · [Tool guide](cubays-timeline/README.en.md)

> **2.6.0 Preview** · Keep the 21 existing tools and Lower Zone. Add 11 tools for the official local helper. Without Cunductor the mixer and local MIDI tools still work.

[Download Windows x64](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/download/v2.6.0/Cubase-Bridge-2.6.0-Windows-x64.zip) · [Mod ZIP, source and checksums](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.6.0)

This independent Windows mod connects Codex to Cubase through the official Cubays SDK. It starts read-only. It has no audio input and no network listener. It is a community project with no endorsement from Cubays or Steinberg.

**Which version should I use?**

| Installation | Recommendation |
| --- | --- |
| Cubase 16.0.10.208 + Cubays 1.3.0-pre.11 + Cunductor 0.7.0 | Use 2.6 for timeline tools. |
| Cubase 16.0.10.208 with [Cubays 1.2.x](https://github.com/Cubays/cubays/releases/tag/v1.2.1) | Use the 2.6 SDK package for mixing. Mixer API tested on Cubase 16.0.10.208 with Cubays 1.2.1. |
| Cubase 16.0.5.174 with [Cubays 1.0.0](https://github.com/Cubays/cubays/releases/tag/v1.0.0) | Use the same SDK package. Cubays 1.2.x does not run on this host. |
| Existing 2.2 installation with the 0.16.3 bridge runtime | Keep [2.2](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.2.0) for built-in transport control and direct timeline editing. |

Use the SDK for the mixer, live gestures, Quick Controls and local MIDI files including Ample articulations. The bridge installer leaves the Cubays core unchanged.

## Using Cunductor

Install [Cubays 1.3.0-pre.11](https://github.com/Cubays/cubays/releases/tag/v1.3.0-pre.11) and [Cunductor 0.7.0](https://github.com/Cubays/cubays-cunductor/releases/tag/v0.7.0) separately for Cubase 16.0.10.208. Both are pre-releases. Install Cunductor next to cubays_bridge in Mods. The bridge checks the Windows helper's SHA-256. One `cubays` MCP registration is enough. Registering the raw helper independently bypasses these filters.

1. Open Codex Bridge in the Lower Zone and Cunductor in the Right Zone. Check `cubase_cunductor_status` for sharing, transport and the permission mode. Use `cubase_timeline_status` on the verified copy. Cunductor starts read-only and checks its own permissions.
2. Try “Find my piano inserts in the full project tree and summarize the MIDI parts.” `cubase_timeline_tracks` covers hidden tracks and closed folders. Use its t- IDs for tracks, p- IDs with `cubase_timeline_plugin` and m- IDs from `cubase_timeline_detail` for MIDI parts. Mixer IDs belong to a separate namespace.
3. Try “Preview a parameter fade from 0.4 to 0.3 over bars 9 through 12, returning to the previous value at bar 13.” `cubase_preview_timeline_automation` uses one-based bars and fractional beats. Plug-in values use 0 to 1, audio volume uses dB and pan uses −100 to 100. The edit replaces points in the span and may enable Read. Playback and Write are unnecessary. Choose `after=back` for the previous value or `stay` to hold the final value. Keep a backup.
4. `cubase_preview_midi_part` moves, copies, splits, mutes or unmutes one unlocked part. Use the local MIDI tools below for guitar articulations. `cubase_song_summary` returns initial tempo, meter and marker counts.
5. After explicit approval in Codex, send the single-use ticket to `cubase_apply_edit` within 120 seconds. If `needs_approval` is true, click **Allow this round** in Cunductor, then tell Codex to continue. The bridge rechecks the copy and uses `resume_ticket` to continue the same task. Preview again after expiry or a project change. For uncertain outcomes check `cubase_cunductor_task_status`. Never resubmit blindly. `cubase_cunductor_task_stop` leaves completed steps intact. Review and save in Cubase.
6. Use `cubase_preview_transport` to preview starting from the cursor, playing a bar range once or stopping. Confirm before committing. **Stop edit** in the Lower Zone only stops a live gesture. Cunductor approvals and tasks appear in the Right Zone.

Live host checks cover reads and previews. New commits and round permissions have synthetic coverage only. Persistence remains untested. The adapter requests MIDI part counts only and omits raw notes, audio, arbitrary commands and task forwarding.

## Review in Cubase

Open **Cubays → Codex Bridge** in the Lower Zone. Select a mixer channel, then an occupied insert. Bars show normalized values. The readouts use the plug-in's display units. The bars are read-only.

1. Ask Codex to preview a parameter edit or live curve. After target checks the panel opens Preview. Tickets last 120 seconds. Use the arrows to browse pending changes.
2. Select the target track. For a single edit turn W off, press Apply, then Confirm within five seconds. Discard invalidates that ticket. You can also confirm in Codex. Each ticket works once across both surfaces.
3. For a live curve, check the time and values. During playback, click **Auto W** and **Confirm W** if offered. Otherwise arm W before previewing. Keep playing until the gesture ends. **Stop edit** ends the gesture and leaves earlier points in Cubase. Check the lane before saving.

Activity keeps the last eight parameter actions in memory and clears on project change. Local MIDI file actions and Cubase history are separate. The header shows local readiness or recent requests. Click the permission badge to refresh the check.

![Offline preview with synthetic data](https://raw.githubusercontent.com/CartersofBarbel/cubase-codex-bridge/v2.4.0/docs/panel-en.png)

## Install and connect

You need Windows x64, Python 3.11+ and Codex CLI. Close Cubase, extract `Cubase-Bridge-2.6.0-Windows-x64.zip`, open PowerShell there and run the commands below. Keep your backup path. If updating an existing registration, skip the last three lines.

```powershell
.\Install.ps1 -CheckOnly
.\Install.ps1
$python = (Get-Command python.exe).Source
$client = "$env:APPDATA\Cubays\mods\cubays_bridge\client\cubays_mcp.py"
codex mcp add cubays -- $python -I -B -u $client
```

Cubays 1.x can also install the inner `cubays_bridge-2.6.0.zip` in Settings → Mods. A direct upgrade from 2.2 needs the copy policy set again. The script migrates it if absent. Restart Cubase and your MCP session and check `cubase_status`.

## Enable editing for one project copy

First, use Cubase to back up your project to **a separate folder**. Keep a single `.cpr` file at the top level. The script below grants write access to an existing copy, so make the copy before running it.

In the same PowerShell window, replace the example path with the path to your copy.

```powershell
.\Set-WriteTarget.ps1 -ProjectCopy "D:\Music\TestCopy\Demo.cpr"
```

Open that copy in Cubase. Ask Codex to confirm the active project and target track, then preview the edit. **Review the preview before you approve it.** Save the project in Cubase when you’re happy with the result.

To return to read-only mode, run `.\Set-WriteTarget.ps1 -ReadOnly`.

## Adjust plug-in parameters

For a single adjustment, leave W off. Try “Find Threshold on the selected track’s second insert. Preview a 0.5 dB reduction. Show the old and proposed values and wait for confirmation.”

### Write plug-in automation

> In the test copy, preview a three-second dip in the second insert’s Gain. After I approve, start playback in Cubase, temporarily arm W, write the curve, restore R/W, then stop and check the result.

1. Position the cursor and approve the target and timing. Codex can use Cunductor to start and stop playback as separate confirmed actions. Keep recording and punch off.
2. When the preview returns `auto_write_available=true`, Codex can enable W during playback and send the gesture. A previously enabled W stays on. Quick Controls and unsupported inserts require manual W.
3. Check `switches_restored` after completion or cancellation. To hear the curve if R was originally off, enable R and leave W off. Save a new version and replay it to check persistence. [Tool calls and limits](cubays-timeline/README.en.md#timed-gestures)

**Test coverage**　On Cubase 16.0.10.208 with Cubays 1.2.1, the 2.5.1 automation logic wrote and replayed 20 s and 30 s VST3 gain curves in the same session. The save, close and reopen test covered a 3.1 s curve in 2.5.0 only. Cubase can change the shape between points.

**If a take stops early**　Write activity can drop while W is still enabled. For `stopped_write_inactive` or `write_activity_missing`, stop playback and check the lane and both switches. Partial writes can remain. Never retry automatically.

## Privacy and recovery

The bridge does not capture audio. MIDI files stay on your computer. The MIDI tools return summaries and edit results. Your client can receive the project path, track names, plug-in settings, and your instructions. Keep project and MIDI files out of public issues.

To restore the previous bridge, close Cubase and run `.\Install.ps1 -Restore "PATH_TO_BACKUP"`. Replace `PATH_TO_BACKUP` with the folder printed during installation. To remove the MCP registration, run `codex mcp remove cubays`.

The SDK package excludes the experimental adapter that uses undocumented host interfaces. Check compatibility again after updating Cubase or Cubays. This independent project is unaffiliated with Steinberg and includes no copy of Cubase, third-party instruments, or music projects.

[Build and test](cubays-timeline/README.en.md#build-and-test) · [Credits and licenses](cubays-timeline/THIRD-PARTY.md)
