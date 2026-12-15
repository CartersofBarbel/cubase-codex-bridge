# Cubase Codex Bridge

[简体中文](README.md) · **English**

Ask Codex to inspect a compressor, adjust selected MIDI notes, or draw a pan curve in **Cubase 16 for Windows**. The bridge connects to your open project through Cubays and **starts in read-only mode**.

[Download for Windows x64](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/download/v2.2.0/Cubase-Bridge-2.2.0-Windows-x64.zip) · [Release notes and checksums](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.2.0) · [Tool guide](cubays-timeline/README.en.md)

## What can I ask Codex to do?

| Task | Example request |
| --- | --- |
| Check a mix | List the inserts on the selected track. Show me the compressor’s threshold and ratio. |
| Edit MIDI | Preview lowering the velocity of the selected notes by 5. How many notes would change? |
| Draw automation | Preview a pan curve from bar 9 to bar 13. Start in the center, move slightly left, then return to center. Keep the existing points. |
| Change a guitar articulation | Check whether I can apply palm mute to the selected Ample Guitar notes. Wait for my approval before applying it. |

You can edit existing MIDI parts, controller events (CCs), and Ample v3 keyswitches directly. You can also apply changes from a local MIDI version to a matching part.

Track volume, pan, and mute automation can be written at specific bars while playback is stopped. For continuous insert parameters, Codex can handle Write (W) and playback after you approve the take.

## Install and connect

**Tested with** Cubase Pro 16.0.5.174 on Windows x64, Cubays 0.16.3, and Python 3.13.

Install [Cubays 0.16.3](https://github.com/Cubays/cubays/releases/tag/v0.16.3), [Python 3.11 or later](https://www.python.org/downloads/windows/), and the [Codex CLI](https://developers.openai.com/codex/cli/). Cubays Terminal is optional.

1. Close Cubase. Download and extract the **Windows x64** ZIP above. Open PowerShell in the extracted folder.
2. Run the checks, install the bridge, and register the local MCP server. The installer backs up and replaces the Cubays runtime. **Keep the backup path it prints.**

```powershell
.\Install.ps1 -CheckOnly
.\Install.ps1
$python = (Get-Command python.exe).Source
$client = "$env:APPDATA\Cubays\mods\cubays_bridge\client\cubays_mcp.py"
codex mcp add cubays -- $python -I -B -u $client
```

3. Start Cubase and open a project. Start a new Codex CLI session, enter `/mcp`, and look for `cubays`. Try this first.

> Use only cubays to check the connection. Tell me whether the project is read-only and how many tracks are visible. Leave the project unchanged.

## Enable editing for one project copy

First, use Cubase to back up your project to **a separate folder**. Keep a single `.cpr` file at the top level. The script below grants write access to an existing copy, so make the copy before running it.

In the same PowerShell window, replace the example path with the path to your copy.

```powershell
.\Set-WriteTarget.ps1 -ProjectCopy "D:\Music\TestCopy\Demo.cpr"
```

Open that copy in Cubase. Ask Codex to confirm the active project and target track, then preview the edit. **Review the preview before you approve it.** You can undo direct timeline edits with **Ctrl+Z**. Save the project in Cubase when you’re happy with the result.

To return to read-only mode, run `.\Set-WriteTarget.ps1 -ReadOnly`.

## How to automate a plug-in fader

**You don’t need to press Play or enable W.** In the approved project copy, place the cursor at the start of the move. Tell Codex the track, insert slot, parameter, values, and duration.

> Use only cubays. On the Vocal track, check the compressor in insert slot 2. Preview a 3-second Threshold ramp from −15 dB to −20 dB at the cursor. Wait until I say “start writing” before you enable Write, start playback, and run the move. Restore the switches afterward.

Check the target and values before approving. Cubase plays through your normal outputs during the take. Avoid touching other faders. Codex stops playback only if it started it and attempts to restore the original W and R settings. If playback is already running, the move starts at the current play position and playback continues afterward.

Expand the automation lane to check the curve. Enable **Read (R)** to hear it on playback. The plug-in must expose a continuous, automatable parameter. Each take can last up to 30 seconds. See the [plug-in automation guide](cubays-timeline/README.en.md#real-time-automation-for-plug-ins-and-quick-controls).

## Privacy and recovery

The bridge does not capture audio. MIDI files stay on your computer. The MIDI tools return summaries and edit results. Your client can receive the project path, track names, plug-in settings, and your instructions. Keep project and MIDI files out of public issues.

To restore the previous runtime, close Cubase and run `.\Install.ps1 -Restore "PATH_TO_BACKUP"`. Replace `PATH_TO_BACKUP` with the folder printed during installation. To remove the MCP registration, run `codex mcp remove cubays`.

The bridge uses undocumented host interfaces. Check compatibility again after updating Cubase or Cubays. This independent project is unaffiliated with Steinberg and includes no copy of Cubase, third-party instruments, or music projects.

[Build and test](cubays-timeline/README.en.md#build-and-test) · [Credits and licenses](cubays-timeline/THIRD-PARTY.md) · [Cubays runtime changes](cubays-context/loader/src/core_main.cpp)
