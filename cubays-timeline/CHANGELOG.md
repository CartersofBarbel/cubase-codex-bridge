# Changes

## 2.6.0 - 2026-12-26 · Preview

- Keep the mixer, local MIDI tools and Lower Zone. Optionally use the official Cunductor 0.7.0 helper for project tracks, part summaries, parameters, transport, timeline automation and MIDI part edits.
- Verify the target file with Cubays 1.3 and expire previews on save or project change. Limit official edits to a verified copy. Preserve the local approval round.
- Host testing covers reads and previews. The new commit path has synthetic tests only. No audio or raw MIDI tools.

## 2.5.1 - 2026-12-21 · Preview

- Check Read before arming Write. Restore it if Write fails. Capture switch values at activity loss, plus elapsed time and the largest UI callback gap.
- Keep the existing stop-on-loss behavior. No automatic rearming or transport commands.

## 2.5.0 - 2026-12-21

- Add opt-in Write arming for real-time insert automation. Check R/W after completion or cancellation and preserve existing user switches. Arrange playback separately.

- Stop Auto W when the host reports a loss of write activity. Report unconfirmed and partial takes separately from completion.

## 2.4.1 - 2026-12-21

- Subscribe to same-project file changes through a local project-data size query. Invalidate track IDs, pending previews and recent activity after Save As or Save New Version. No project settings are written.

## 2.4.0 - 2026-12-21

### Added
- Inspect inserts, parameters, pending curves and recent activity in the bilingual Codex Bridge tab in the Lower Zone.
- Confirm a preview in two steps on its target track, discard it or stop an active bridge gesture. Read-only projects cannot commit.
- Browse parameters in the official offline renderer. The synthetic curve fixture builds separately and is excluded from packages.

### Compatibility
- This SDK preview does not arm Write, control transport or edit the timeline directly. Keep 2.2 for these features.

## 2.3.0 - 2026-12-21

Local development build only.

### Changed
- Use the Cubays 1.2.1 SDK and optional device identity service. Live timeline, host commands and automatic transport stay in the separate native development target. The installer preserves CubaysCore.dll.
- Store the project policy outside the mod directory. Re-select your copy when moving from 2.2 via the Mods page.

### Fixed
- Reject stale parameter previews and stop gestures when mappings or plug-in identities change.
- Report unavailable timeline and transport features before writing.

## 2.2.0 - 2026-12-15

### Added
- Manage Write and playback for confirmed insert automation.
