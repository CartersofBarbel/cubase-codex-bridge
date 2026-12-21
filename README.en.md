# Cubase Codex Bridge 2.5.1 · Preview

**Local test build.** When R and W are both off, Auto W requests Read and checks it before enabling Write. It leaves pre-existing Read and Write settings under user control. In `cubase_automation_status`, check `read_prepared`, `inactive_at_ms`, `read_at_loss`, `write_at_loss` and `max_tick_gap_ms`. These report observations on the UI thread. If recording activity drops, inspect the lane and the switches. A completed gesture does not prove persistence.

> **Auto W preview.** Save, close, reopen and replay were verified for a 3.1 s insert curve on Cubase 16.0.10.208 and Cubays 1.2.1. A longer take can stop early even with W enabled. Check the result after each take.

[简体中文](README.md) · **English** · [Tool guide](cubays-timeline/README.en.md)

This independent Windows mod connects Codex to Cubase through the official Cubays SDK. It starts read-only. It has no audio input and no network listener. It is a community project with no endorsement from Cubays or Steinberg.

**Which version should I use?**

| Installation | Recommendation |
| --- | --- |
| Cubase 16.0.10.208 with [Cubays 1.2.x](https://github.com/Cubays/cubays/releases/tag/v1.2.1) | Use the 2.5 SDK package for mixing. Mixer API tested on Cubase 16.0.10.208 with Cubays 1.2.1. |
| Cubase 16.0.5.174 with [Cubays 1.0.0](https://github.com/Cubays/cubays/releases/tag/v1.0.0) | Use the same SDK package. Cubays 1.2.x does not run on this host. |
| Existing 2.2 installation with the 0.16.3 bridge runtime | Keep [2.2](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.2.0) for built-in transport control and direct timeline editing. |

2.5 uses public services for track lists, insert parameters and Quick Controls. It can edit local MIDI file copies, including supported Ample articulations. It does not access the live timeline, execute host commands or manage playback. The standard installer keeps CubaysCore.dll untouched.

## Review in Cubase

Open **Cubays → Codex Bridge** in the Lower Zone. Select a mixer channel, then an occupied insert. Bars show normalized values. The readouts use the plug-in's display units. The bars are read-only.

1. Ask Codex to preview a parameter edit or live curve. After target checks the panel opens Preview. Tickets last 120 seconds. Use the arrows to browse pending changes.
2. Select the target track. For a single edit turn W off, press Apply, then Confirm within five seconds. Discard invalidates that ticket. You can also confirm in Codex. Each ticket works once across both surfaces.
3. For a live curve, check the time and values. During playback, click **Auto W** and **Confirm W** if offered. Otherwise arm W before previewing. Keep playing until the gesture ends. **Stop edit** ends the gesture and leaves earlier points in Cubase. Check the lane before saving.

Activity keeps the last eight parameter actions in memory and clears on project change. Local MIDI file actions and Cubase history are separate. The header shows local readiness or recent requests. Click the permission badge to refresh the check.

![Offline preview with synthetic data](https://raw.githubusercontent.com/CartersofBarbel/cubase-codex-bridge/v2.4.0/docs/panel-en.png)

## Install and connect

Use the local 2.5.1 Windows x64 test bundle. You need Windows x64, Python 3.11+ and Codex CLI. Close Cubase, extract the bundle, open PowerShell there and run the commands below. Keep your backup path. If updating an existing registration, skip the last three lines.

```powershell
.\Install.ps1 -CheckOnly
.\Install.ps1
$python = (Get-Command python.exe).Source
$client = "$env:APPDATA\Cubays\mods\cubays_bridge\client\cubays_mcp.py"
codex mcp add cubays -- $python -I -B -u $client
```

Cubays 1.x can also install the inner `cubays_bridge-2.5.1.zip` in Settings → Mods. A direct upgrade from 2.2 needs the copy policy set again. The script migrates it if absent. Restart Cubase and your MCP session and check `cubase_status`.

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

1. Position the cursor and approve the preview, including the target and timing. With permission, Codex can operate Cubase’s transport menu. Otherwise arrange playback separately. The SDK has no transport control. Keep recording and punch off.
2. When the preview returns `auto_write_available=true`, Codex can enable W during playback and send the gesture. A previously enabled W stays on. Quick Controls and unsupported inserts require manual W.
3. Check `switches_restored` after completion or cancellation. To hear the curve if R was originally off, enable R and leave W off. Save a new version and replay it to check persistence. [Tool calls and limits](cubays-timeline/README.en.md#timed-gestures)

**Tested on Cubase 16.0.10.208 with Cubays 1.2.1.** A 3.1 s insert gesture replayed after saving and reopening a test copy. A 6.2 s ramp played back in the same session at a later project position. Cubase can change the shape between points. In other takes, Write activity dropped while W was still enabled. If the bridge reports `stopped_write_inactive` or `write_activity_missing`, stop playback, inspect the lane and check R/W. Earlier points may remain. Never resubmit automatically.

## Privacy and recovery

The bridge does not capture audio. MIDI files stay on your computer. The MIDI tools return summaries and edit results. Your client can receive the project path, track names, plug-in settings, and your instructions. Keep project and MIDI files out of public issues.

To restore the previous bridge, close Cubase and run `.\Install.ps1 -Restore "PATH_TO_BACKUP"`. Replace `PATH_TO_BACKUP` with the folder printed during installation. To remove the MCP registration, run `codex mcp remove cubays`.

The SDK package excludes the experimental adapter that uses undocumented host interfaces. Check compatibility again after updating Cubase or Cubays. This independent project is unaffiliated with Steinberg and includes no copy of Cubase, third-party instruments, or music projects.

[Build and test](cubays-timeline/README.en.md#build-and-test) · [Credits and licenses](cubays-timeline/THIRD-PARTY.md)
