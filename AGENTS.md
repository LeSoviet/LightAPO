# LightAPO - Agent Guide

LightAPO is a standalone Windows audio toolkit that replaces Equalizer APO, Peace, Realtek Audio Console controls and Free PC Audio Recorder in one native C++/Win32 app.

## Portable agent rules (self-contained)

This repo is self-contained: these rules apply in any clone, on any machine, with any agent tool or none. Optional user-level or workspace-level rules may add to — never replace — this block; identical wording across layers is intentional (loaders merge texts, they do not enforce precedence), so a rule needed everywhere is repeated verbatim instead of referenced.

- Precedence: explicit user request > safety/Safe testing > this file > active repo skill > memory/history (never normative).
- Safe by default (phase 1): investigation, tests, subagents, audits and docs-only work do not launch/close/kill/elevate/install/schedule apps, send synthetic input, trigger UAC, or touch the user's live session. Pure tests, static review, sandbox runs and attach-only measurement only; report what was not verified live.
- Delivery (phase 2): only the parent session, only for code changes, only with the user present or on explicit request in this session. Subagents never deliver; they hand back build + checks + what was not verified live. A phase-2 code edit ends with the local rebuild installed/running (the copy this machine actually runs) left open for the user to test, with checks reported. Docs/rules-only and audit tasks end at phase 1 with a plain report.
- Context zoom in debugging, fixes and edits (micro/macro): zoom in (micro) = smallest repro and exact call site before changing code; zoom out (macro) = who contains/controls it, who consumes the result, and shared state (caches, registries, handles, config) before editing shared infrastructure. A symptom in several surfaces ⇒ shared layer, zoom out; in exactly one place ⇒ zoom in. Enumerate every consumer/writer and re-check aliasing, cache-key completeness and cross-context reuse. Declare the level when diagnosing (not for trivial edits). This condensed form is the portable method; a fuller method in optional user-level rules may expand it when present, never contradict it.
- Git/language: never commit/push/tag/publish unless explicitly asked; Conventional Commits in English. Chat in Spanish; code, docs and artifacts in English.
- Verification/tests by phase: while iterating, compile only (use the repo's fast/skip-tests build path when one exists) and run only the pure test exe when pure logic changed. The full gate — complete build, full test set, installer/sandbox and visual checks — runs at phase-2 delivery, pre-release or release only; never run slow or invasive suites per iteration. Report actual output; if a check was not run or failed, say so plainly.

Canonical homes: invariants here, UI rules in `skills\lightapo-ui\SKILL.md`, task detail in `skills\lightapo-engineering\SKILL.md`. `docs\memory.md` is a non-normative handoff log.

## Commands

| Command | Purpose |
|---|---|
| `scripts\build.bat` | Build APO DLL, GUI, setup executable and test binaries. `scripts\build.bat skip-tests` = DLL+GUI only, no test/setup binaries (iteration fast path) |
| `build\test_engine.exe` | Verify DSP engine/config loading |
| `build\test_com.exe` | Verify APO COM exports and offline processing pipeline |
| `scripts\release-local.ps1 -BackupDir <dir>` | Build, test, package, optionally update backup and install the same build locally (verifies installed hash) |
| `scripts\install.ps1` | Manual elevated installer (same logic embedded in the setup executable) |
| `scripts\uninstall.ps1` | Elevated uninstaller (restores endpoint backup and removes files) |
| `docs\testing-checklist.md` | Manual/VM/tester verification checklist for clean machines and hardware matrix |

Add `-NoInstall` to `release-local.ps1` to build/package without installing locally.

## Versioning

- Single source of truth: `src/common/app_version.h` (`LIGHTAPO_VERSION_MAJOR/MINOR/PATCH`, `LIGHTAPO_VERSION_ANSI`, `LIGHTAPO_VERSION_WIDE`).
- The GUI window title shows `LightAPO v<version>`; the setup executable and its VERSIONINFO include the same header.
- Bump only `app_version.h`, rebuild, then release. Do not duplicate version strings in source or scripts.

## Architecture

- `src/apo/LightAPO.cpp` - APO COM DLL (`IAudioProcessingObject`, `IAudioSystemEffects`).
  - Watches `config.txt` and rebuilds the DSP engine with a short crossfade.
  - Publishes output meter data to `meter.bin` (`src/common/meter_shared.h`).
  - Publishes pre-EQ stereo input to a shared ring buffer (`flat.bin`, `LightEqFlatShared`, 240000 frames) for flat recording, only while the recorder heartbeat (`recorder_tick`) is recent.
  - APO CLSID is stable product identity; do not change it.
- `src/apo/apo_engine.cpp` - DSP engine: preamp, low shelf, 31-band graphic EQ, minimum-phase filters.
- `src/apo/limiter.*` - optional output limiter used by `EqEngine` (moving minimum, release and cascaded box filters over the lookahead). The gain must never step or rise above what a delayed sample needs.
- `src/common/config_format.*` - config/profile text format and portable path resolution.
  - `lighteq_data_dir()` resolves `%ProgramData%\LightAPO`; if that does not exist but legacy `%ProgramData%\LightEQ` exists, it falls back to the legacy directory.
  - Paths: `config.txt`, `meter.bin`, `flat.bin`, `profiles\`, `history\`, `active_profile.txt`.
  - Config format: `enabled`, `preamp_db`, `lowshelf_fc`, `lowshelf_gain_db`, `graphic_eq=freq:gain,...` (31 bands from 20 Hz to 20 kHz).
- `src/gui/eq_gui.cpp` - single custom-drawn GDI+ Win32 UI: main window, More settings (including automatic update check), Microphone, Connectors, Presets window, Recent recordings window, tray icon/menu.
  - Update check: background WinHTTP GET to GitHub Releases `latest` (max once per 24 h, cached in `HKCU\Software\LightAPO`, toggle `UpdateCheckEnabled`), never downloads or executes anything; only opens the release page via `ShellExecuteW`.
  - Diagnostics in More copies a system report (OS, settings, Realtek detection, APO registration/endpoints, update state, tails of `lightapo.log`/`install.log`) with `%USERPROFILE%` redacted. `log_line()` appends to `%ProgramData%\LightAPO\lightapo.log` (rotated at 512 KB).
- `src/gui/tray.cpp` - tray icon states and menu (salvaged from tray_logic); `src/gui/tray_logic.h` holds pure tray rules.
- `src/gui/lightlink.*` - vendored LightLink file bus used by the GUI UI thread only: polls `cmd\apo\*.cmd` every 1 s and publishes `%LOCALAPPDATA%\LightSuite\link\state\apo.state` only when the serialized state changed (2 s heartbeat while unchanged, inside the hub's 4 s TTL) and drains `cmd\apo\*.cmd` (`preset_next`/`preset_prev`/`preset_set`, `toggle_eq`, `toggle_limiter`, `toggle_auto_clip`, `record_toggle`, `record_pause_toggle`, `show_window`, `preamp_set`/`bass_gain_set`/`bass_freq_set`, `discard_changes`, `refresh`) through the same actions as the tray quick panel and main toggles, without modal prompts. `scripts/build.bat` builds it into the GUI exe only.
- `src/gui/mixer_window.cpp/.h` - mixer window: one strip per app (volume, pan, mute, solo) and a master strip with the limiter controls.
- `src/gui/mixer_sessions.cpp/.h` - Windows audio session backend on the default output. Solo mutes other apps and Windows remembers that mute, so apps muted by solo are saved in `HKCU\Software\LightAPO\MixerSoloMuted` before muting and restored on exit, or on the next start after a crash. Keep that order.
- `src/gui/mixer_logic.h` - pan, fader and solo rules without Windows calls; covered by `test_engine`.
- `src/gui/recorder_setup_window.cpp/.h` - Recorder setup window opened by the Recorder `Setup` button (source triple segmented switch, application audio selector, auto-level switch, Apply EQ switch, MP3/MP4 output format); embedded child of main when `EmbeddedWindows` is on.
- `src/gui/audio_recorder.cpp/.h` - WASAPI microphone capture, flat pre-EQ tap for stereo mix, loopback fallback, resampling, mixing, pause/resume, auto-level/limiter and MP3 encoding.
- `src/gui/rtk_audio.cpp/.h` - Realtek COM/Core Audio backend (popup toggle, mic controls, jack retasking, recording mode).
- `src/setup/setup.cpp` - self-contained setup/uninstaller executable with a custom LightCleaner-style Win32 UI (`LightAPO.Setup`, 560x396 logical, theme, DirectWrite via `ui_text.cpp`, `setup.manifest` asInvoker): embeds payload as RCDATA, extracts to a secure temp folder, runs `install.ps1`/`uninstall.ps1`. Shows live audio output detection (active MMDevices render endpoints + driver + OK/warning) and a two-step install flow: options page (shortcuts, launch, audio check) then injection target page (All playback devices vs Selected output device, persisted in `HKLM\SOFTWARE\LightAPO\InjectionTarget[Guid]`). Clicking Install/Uninstall elevates UAC with `--auto-install` / `--auto-uninstall`; the elevated process starts the action automatically and shows the Done/result page (no second confirmation click). Uninstall UI has custom confirmation with an optional remove-data checkbox. Keeps `--quiet`, `--remove-data`, `--extract <dir>`, `--wait-pid <pid>` automation modes; installs `Uninstall.exe`, registers the HKLM Uninstall entry, and launches the app unelevated only when Finish is clicked on a successful Done page (closing Done with X never launches; `--quiet`/unattended never launches). The AUDIO OUTPUT card shows `OK`/`No output` right-aligned on the driver/hint line.
- `resources/` - app icon, Win32 resource script, default config and bundled public profiles.
- `scripts/` - build, install, uninstall and local release workflow.
- `docs/screenshots/` - README demo GIF and collages.

## Recorder Invariants

- Stereo recording is **flat** by default: use the APO pre-EQ ring buffer (`flat.bin`) when active; fall back to WASAPI loopback only if the tap is unavailable. A tap that does not advance may just mean silence: switch only while the loopback is audible and the tap is still, and return when the tap advances (`src/gui/flat_fallback.h`). Only when the user enables `Apply EQ` record the default output loopback post-EQ through the event-driven loopback capture.
- Output: MP3 default or MP4 (`Output: MP3/MP4` toggle left of Record, registry `RecorderMp4`), saved to `Music\LightAPO Recordings`. MP3: 44.1 kHz stereo 128 kbps via Media Foundation SinkWriter. MP4: AAC 44.1 kHz stereo 128 kbps + H.264 320x180 black 5 fps video track (for X/Twitter compatibility). `Apply EQ` records stereo mix from the default output loopback post-EQ; off keeps the flat tap.
- Pause must freeze the timer and discard captured audio while paused; Resume continues in the same file.
- Auto-level only applies when source is Microphone + Stereo mix. Moving a manual Mic/Stereo slider turns auto-level off and applies manual gains immediately, including while recording.
- Auto-level keeps stereo as reference and adjusts only the mic with fast attenuation, slow boost and an RMS limiter; do not raise max gain aggressively without re-testing quiet-microphone cases.
- Recent recordings: per-row **Copy** then **Play/Stop**; Copy uses `CF_HDROP` with copy drop effect so `Ctrl+V` works in Explorer/Discord/WhatsApp. Playback uses Media Foundation `IMFSourceReader` audio decoding into `waveOut` (`src/gui/recording_player.*`), one file at a time; never use MCI `mpegvideo`, which creates a visible video window for MP4.

## UI Rules

- All layout is logical at 96 DPI and scaled by `g_scale`; use existing helpers (`px`, `draw_text`, `fill_round`, `draw_thumb`, `draw_plain_button`, `draw_action_button`).
- Preserve theme colors, hover/pressed states and live-state reads (never cache toggle state without reading system state).
- Header order: profile button, Save icon, Ignore icon, Settings, power-icon Bypass. Bypass/EQ and CLIP are controls: active state uses `g_theme.accent` + `g_theme.on_accent`, neutral = off; CLIP turns red only while clipping.
- Tray icon states: green = EQ on, grayscale = EQ off, red dot overlay = recording (combined states supported).
- Tray menu: Show quick panel (checked, `HKCU\Software\LightAPO\TrayMiniLayout`, default on), Open LightAPO, EQ Enabled, Auto clip, Presets submenu, Recorder submenu (Record/Stop, Pause/Resume, Auto-level, Source, Recent recordings), Settings, Quit. Tray left click opens the custom quick panel (class `LightAPOTrayFlyout`, 324 logical px wide, anchored bottom-right of the anchor monitor work area with an 8 px scaled margin, scrolls when short): header with icon/name/version/status, EQ On/Bypassed, preset prev/next, TONE sliders for Preamp (`preamp_db`), Bass gain (`lowshelf_gain_db`) and Bass freq (`lowshelf_fc`) with drag/click/wheel editing that marks the preset unsaved and saves through the normal debounce, Auto clip switch, Record/Stop and Pause/Resume, Discard changes with inline Are you sure? Yes/No confirmation, plus Refresh and Open LightAPO rows (Open LightAPO last, at the bottom); Quit is never inside the panel. Opening the panel never shows the main window. Double click opens the main window; when Show quick panel is off left click does nothing (no notification). Closes on outside click (any mouse button), deactivation, capture loss, Escape and WM_CLOSE; 200 ms watchdog when neither foreground nor capture; guard against double open; arm close handlers after show/focus.
- Do not add literal tutorial text where concise labels suffice; keep status feedback contextual.

### UI Spacing and Text Hierarchy (required for every UI change)

- **Spacing scale**: use 4/8/12/16 logical px steps. Card padding 12-16 px; 8 px gap between cards; at least 8 px between controls or buttons; at least 8 px between a list/card and its scrollbar on both sides (center scrollbars in their gutter). Never leave a control closer than 8 px to a card edge, another control, or the window edge.
- **Text hierarchy (never flat)**: every screen must visually distinguish these levels with font size, weight, and color:
  1. Page title - largest semibold font, primary text color.
  2. Subtitle / description - small regular font, secondary text color, directly under the title.
  3. Column / section headers - semibold font (uppercase eyebrow for list sections), secondary text color.
  4. Body, controls and values - regular body font, primary text color.
  5. Hints, empty states and metadata - small regular font, secondary text color.
  6. Feedback / status - small semibold font, accent color (or primary when transient), never the same style as a hint.
- Before finishing any UI change, capture and inspect a screenshot: check grid alignment (>= 8 px gutters; scrollable lists keep a standardized 12 px between content and scrollbar in Presets/Snapshots/Recordings/Mixer — slider/EQ bars are not scrollbars and are exempt), and that description, section headers, bodies, hints and status are distinguishable at a glance.
- **Interaction direction**: mouse wheel up increases the value under the cursor (sliders/knobs) or scrolls lists toward the top; wheel down decreases the value or scrolls toward the end. Dragging up/right increases; scrollbar thumbs move down/right as the scroll offset grows. Never invert wheel, drag or scrollbar direction.
- **Strict colors and theme**: never hardcode button colors or use fixed green/red for actions. Positive/confirm/active controls (Save/OK, Play, Record, Bypass/global on-off, auto-clip, selected toggles and active state labels) use `g_theme.accent` with `g_theme.on_accent` for text/icons. Cancel/discard/negative controls (Ignore/discard, Pause, Stop) stay neutral (`control` / `control_hover` / `control_pressed` / `control_border` / `text`). Green/red remain only for meters, clipping/recording indicators and non-button semantic marks; the meter palette (`Theme::green`/`yellow`/`red`) is derived in `load_theme()` by tinting those semantic colors with the current Windows accent, never hardcoded in windows. When changing theme colors, apply them through `Theme`/`g_theme` (and `mixer_set_theme` for the mixer) so light/dark and user accent stay in sync; no per-window one-off palettes.
- **Strict typography and icons**: use only the shared fonts (`g_font`, `g_small_font`, `g_small_bold_font`, `g_title_font`, `g_header_font`, `g_button_font`, `g_icon_font`) and the existing text hierarchy; never create ad-hoc fonts or draw text with GDI when `draw_text`/DirectWrite applies. All button labels across main, presets, recordings, prompts and mixer use the same 13 px semibold button font (`g_button_font` / mixer `button_font`); fields/selectors keep body font. Use native Windows icon glyphs through `g_icon_font` (Segoe Fluent Icons, fallback Segoe MDL2 Assets) for chevrons (U+E70D down, U+E70E up) and similar controls; never hand-draw pixelated 1 px GDI chevrons or arrows.
- **Strict popup placement**: every dropdown/popup menu must be anchored to its trigger rect: convert the logical trigger rect to physical pixels with `px()`, then `ClientToScreen()`, open left-aligned below the control with an 8 px logical gap, flip above only when it would leave the monitor work area, and clamp horizontally to that work area. Never open popups at the cursor or at an unrelated/stale position.
- **Strict prompts and preset flow**: prompt/dialog content uses the full inner width (`x=26, w=368` in a 420 px prompt), centered message text (horizontal and vertical) and centered button group; never reuse off-center hard-coded rects. In the Presets window, selecting a preset/snapshot closes Presets so the user lands on the main window (Save/Discard live there); the preset list rows only expose a `Delete` text button (user presets; hover/pressed fills with `accent` + `on_accent`, disabled uses neutral), not Save/Rename, and the header button (`Back`/`Snapshots` at 592..696, y=23..53 centered in the header card; no Close button in Presets) uses the same `draw_plain_button` style as `Source`/`Recordings`, text-only and centered — never custom icon buttons there. Every preset row (yours and defaults) and every snapshot row uses the star icon U+E734. Mixer is a sub-window: its 960x824 authored canvas is uniformly scaled by `kLayoutScale` (880/960) to fit the 880x756 client exactly and centered if the work-area clamp shrinks it, so its close button is clearly separated from main's close button and cannot be misclicked. Do not add Close/Back buttons where the native title bar or the top-right navigation button already covers the action.

## Installer and Data Rules

- Never hardcode user directories, drive letters or absolute `C:\...` paths in runtime code. Use `%ProgramData%`, `%ProgramFiles%`, shell known folders, and repo-relative paths.
- Installer migrates legacy `%ProgramData%\LightEQ` files into `%ProgramData%\LightAPO` when present. Setup embeds all bundled public profiles and `default_config.txt`.
- Do not bundle personal presets or default to a personal profile; fall back to `Default`.
- Endpoint setup preserves/migrates endpoints that use Equalizer APO or LightAPO; Equalizer APO is optional, never a runtime dependency.
- `backup.json` must never restore Equalizer APO CLSIDs; uninstall sanitizes those values.
- Setup must overwrite `Uninstall.exe` on upgrades (`CopyFileW(..., FALSE)` semantics: FALSE overwrites).
- Injection target: `install.ps1` accepts `-Target all|selected`, `-TargetEndpoint <GUID>`, `-NoDesktop`, `-NoStartMenu` (defaults keep all active/previous endpoints and both shortcuts). Selected mode configures only the chosen endpoint, restores/detaches other endpoints previously configured by LightAPO from `backup.json`, validates the GUID, and aborts if the endpoint is missing. Target is persisted in `HKLM\SOFTWARE\LightAPO\InjectionTarget` / `InjectionTargetGuid`; `uninstall.ps1` removes that key. The setup UI preloads the saved selection.

## Build Notes

- GUI link libs include `mfplat`, `mfreadwrite`, `mf`, `mfuuid`, `winmm`, `propsys`, `shell32`, `gdi32`, `comctl32`, `ole32`, `oleaut32`, `uuid`, `user32`, `advapi32`.
- APO DLL links `audiobaseprocessingobject`, `audioeng`, `audiomediatypecrt`, `legacy_stdio_definitions`, `ole32`, `oleaut32`, `advapi32`, `uuid`, `user32`.
- `build.bat` discovers Visual Studio via `VSINSTALLDIR`, `vswhere`, then common `%ProgramFiles%` paths.
- Resource compiler runs from repo root so `setup.rc` can include `src\common\app_version.h`.

## Working Rules for Agents

- Read this file and the relevant `skills\` guide before editing.
- Keep changes focused; match existing naming/style; no broad refactors unless requested.
- Never commit, push, tag or publish releases unless the user explicitly asks.
- Never expose local user paths, personal data or machine-specific configuration in docs, tests, comments or code.
- After code changes run `scripts\build.bat`, `build\test_engine.exe` and `build\test_com.exe` (canonical test set for every code change); for UI/recorder changes also verify the affected flows manually or with controlled smoke tests and inspect real window captures (PrintWindow) across the affected windows, on an instance launched by the parent in phase 2, or by the user live (there is no same-session GUI sandbox: the single-instance mutex forwards to the live instance).
- **Delivery by change type (phase 2 only, parent session; Portable agent rules above govern):**
  - **UI/style-only changes** (layout, fonts, colors, icons, spacing, chrome, wording, hover/focus states): do **not** rerun the setup installer, APO driver reinstall or COM/endpoint registration. Build, run tests, stop the previous GUI process, launch `build\LightAPO.exe` and leave it open so the user can inspect the result; optionally replace only `%ProgramFiles%\LightAPO\LightAPO.exe` if already elevated.
  - **Real logic/runtime changes** (APO/DSP, COM/endpoint registration, installer/uninstaller/setup payload, paths/config affecting audio runtime, service behavior): full local install via `scripts\release-local.ps1 -BackupDir <backup-dir>` (accept UAC), verify installed `LightAPO.exe`/`LightAPO.dll` hashes match `build\`, and leave the installed `LightAPO.exe` open.
  - Releases or explicit user requests always use the full release workflow. If UAC/install is blocked or a check was skipped, report it plainly with the running build/version.
- When releasing: update `app_version.h`, run `release-local.ps1 -BackupDir <backup-dir>` (installs the same build locally), then commit/tag/push/publish with clean repo status.

## Memory

`docs\memory.md` is the shared floating memory for this repository, used as a short internal handoff between models, chats and sessions.

- Read the newest/current handoff entries at the top of `docs\memory.md` at the start of every task, after this file. Older entries are historical log: informative, never normative; an invariant learned there must be promoted into this file or a skill.
- After any meaningful change, merge, release, investigation or design decision, update `docs\memory.md` (newest entry first) with date, commit/tag, files touched, summary of the change, how it was verified and open follow-ups.
- Keep entries concise bullets; when the log grows long, archive superseded entries instead of silently leaving contradictions: current-state truth lives in this file/skills/code, memory records what happened.
- Never put secrets, tokens, personal paths or machine-specific configuration in it.

## Skills

- `skills\lightapo-engineering\SKILL.md` - implementation and debugging guide for APO, GUI, recorder and installer changes.
- `skills\lightapo-ui\SKILL.md` - mandatory UI/style rules and the UI-only verification/deployment workflow (read before any UI change).
- `skills\lightapo-release\SKILL.md` - version bump, packaging, backup and release checklist.
