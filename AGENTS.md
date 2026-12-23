# LightAPO - Agent Guide

LightAPO is a standalone Windows audio toolkit that replaces Equalizer APO, Peace, Realtek Audio Console controls and Free PC Audio Recorder in one native C++/Win32 app.

## Commands

| Command | Purpose |
|---|---|
| `scripts\build.bat` | Build APO DLL, GUI, setup executable and test binaries |
| `build\test_engine.exe` | Verify DSP engine/config loading |
| `build\test_com.exe` | Verify APO COM exports and offline processing pipeline |
| `scripts\build.bat ui-test`, then `dotnet run --project src\tests\ui -c Release -- .` | Drive an isolated copy of the app (FlaUI) and check controls, keyboard, hover and window behavior; screenshots go to `build\ui-shots` |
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
  - Watches `config.txt` and rebuilds the DSP engine with a short crossfade. The last guard (`keep_within_full_scale`) must never change the volume in steps.
  - Publishes output meter data to `meter.bin` (`src/common/meter_shared.h`).
  - Publishes pre-EQ stereo input to a shared ring buffer (`flat.bin`, `LightEqFlatShared`, 240000 frames) for flat recording, only while the recorder heartbeat (`recorder_tick`) is recent.
  - APO CLSID is stable product identity; do not change it.
- `src/apo/apo_engine.cpp` - DSP engine: preamp, low shelf, minimum-phase filter with the curve of the equalizer.
- `src/apo/limiter.*` - optional output limiter used by `EqEngine` (moving minimum, release and cascaded box filters over the lookahead). The gain must never step or rise above what a delayed sample needs.
- `src/common/config_format.*` - config/profile text format and portable path resolution.
  - `lighteq_data_dir()` resolves `%ProgramData%\LightAPO`; if that does not exist but legacy `%ProgramData%\LightEQ` exists, it falls back to the legacy directory.
  - Paths: `config.txt`, `meter.bin`, `flat.bin`, `profiles\`, `history\`, `active_profile.txt`.
  - Config format: `enabled`, `preamp_db`, `lowshelf_fc`, `lowshelf_gain_db`, `graphic_eq=freq:gain,...` (31 bands from 20 Hz to 20 kHz in `Original`, 512 calculated points in the other modes) and `eq_mode`, `original_eq`, `simple_eq`, `advanced_eq` with the bands of each mode. It always has the settings in use, also with `enabled=0` and without Save; the app opens with them.
- `src/gui/eq_gui.cpp` - the main window: state, actions, mouse, keyboard, timers, tray and start of the program. `src/gui/app.h` is what it offers to the pages.
- `src/gui/page_main.cpp`, `src/gui/page_settings.cpp` - what is on screen. A page is a function that receives a `Ui` and puts texts and controls on it; the same function runs to paint, to find what is under the mouse, for the keyboard, screen readers and tests. Add a control in one place and all of that works.
- `src/gui/ui_kit.*` - drawing helpers, fonts and the look of every control. `src/gui/ui_theme.*` - the colors of the themes.
  - Update check: background WinHTTP GET to GitHub Releases `latest` (max once per 24 h, cached in `HKCU\Software\LightAPO`, toggle `UpdateCheckEnabled`), never downloads or executes anything; only opens the release page via `ShellExecuteW`.
  - Help in Settings (`src/gui/page_help.cpp`, text in `diagnostics_logic.*`) shows the report as a GitHub issue; Copy and Send report use exactly that text. Folders of any user become `%USERPROFILE%`. Its two text boxes are real `EDIT` windows that exist only while the page is open. `kReportEmail` is empty until the project defines an address, and then there is no Send report button; it only opens a draft in the mail app. `log_line()` appends to `%ProgramData%\LightAPO\lightapo.log` (rotated at 512 KB).
- `src/gui/page_lists.cpp` - the pages Presets and Recordings, and the preset menu of the main page. `list_logic.h` holds how a list moves. `src/gui/presets.*` and `src/gui/recordings.*` work with the files (and play one recording at a time); they draw nothing.
- `src/gui/page_eq.cpp` - the equalizer card in its three modes: `Original` (31 faders), `Simple` and `Advanced` (points on a curve). The math is in `src/common/eq_modes.*`, without Windows calls and covered by `test_engine`.
- `src/gui/spectrum.cpp`, `src/gui/spectrum_logic.h` - the sound behind the curve of `Advanced`. It reads `flat.bin` with the heartbeat of the recorder, only while it is on screen, and erases the sound when it stops, unless a recording is running.
- `src/gui/page_mixer.cpp` - the folding mixer of the main page: one strip per app (volume, balance, mute, solo) and the limiter. Closing it ends any solo.
- `src/gui/mixer_sessions.cpp/.h` - Windows audio session backend on the default output. Solo mutes other apps and Windows remembers that mute, so apps muted by solo are saved in `HKCU\Software\LightAPO\MixerSoloMuted` before muting and restored on exit, or on the next start after a crash. Keep that order.
- `src/gui/accessibility.*` - UI Automation view of the painted controls; loaded only when a screen reader or a test asks. `accessibility_logic.h` holds the Tab and arrow rules, covered by `test_engine`.
- `src/common/app_identity.h` - window class, mutex and registry key; `LIGHTAPO_TEST_INSTANCE` gives the UI test copy its own.
- `src/gui/mixer_logic.h` - pan, fader and solo rules without Windows calls; covered by `test_engine`.
- `src/gui/audio_recorder.cpp/.h` - WASAPI microphone capture, flat pre-EQ tap for stereo mix, loopback fallback, resampling, mixing, pause/resume, auto-level/limiter and MP3 encoding.
- `src/gui/rtk_audio.cpp/.h` - what only the Realtek driver offers (front panel question, separate inputs, use of each connector, noise and echo of the microphone).
- `src/gui/audio_devices.*`, `src/gui/microphone.*` - Core Audio code that works with any driver: lists of microphones and sound cards, their connectors, volume, boost, automatic gain, format and level. Ask each device what it offers; never keep a list of brands.
- `src/gui/connectors.h` - what a connector is and how to place the ones that the Realtek driver does not place; covered by `test_engine`.
- `src/tests/fake_audio.cpp` - made-up sound card, recorder and apps for `LightAPOTest.exe`. Whatever the four real audio files gain, it needs too.
- `src/setup/setup.cpp` - self-contained setup executable: embeds payload as RCDATA, extracts to temp, runs `install.ps1`, installs `Uninstall.exe` and uninstall registry entry, self-elevates via `ShellExecuteEx`.
- `resources/` - app icon, Win32 resource script, default config and bundled public profiles.
- `scripts/` - build, install, uninstall and local release workflow.
- `docs/screenshots/` - README pictures. Make them again with `dotnet run --project src\tests\ui -c Release -- . --readme` when the window changes; never use pictures of a real PC.

## Recorder Invariants

- Stereo recording must remain **flat**: use the APO pre-EQ ring buffer (`flat.bin`) when active; fall back to WASAPI loopback only if the tap is unavailable. A tap that does not advance may just mean silence: switch only while the loopback is audible and the tap is still, and return when the tap advances (`src/gui/flat_fallback.h`). Never record post-EQ output for stereo mix.
- MP3 output: 44.1 kHz stereo, 128 kbps via Media Foundation SinkWriter, saved to `Music\LightAPO Recordings`.
- Pause must freeze the timer and discard captured audio while paused; Resume continues in the same file.
- Auto level only applies when the source is Both. Moving a manual Mic/Stereo slider turns auto-level off and applies manual gains immediately, including while recording.
- Auto-level keeps stereo as reference and adjusts only the mic with fast attenuation, slow boost and an RMS limiter; do not raise max gain aggressively without re-testing quiet-microphone cases.
- Recordings page: per-row **Copy** then **Play/Stop**; leaving the page stops the playback. Copy uses `CF_HDROP` with copy drop effect so `Ctrl+V` works in Explorer/Discord/WhatsApp. Playback uses MCI (`winmm.lib`), one file at a time.

## UI Rules

- All layout is logical at 96 DPI and scaled by `g_scale`; use the helpers and controls of `ui_kit.h`. The window changes its size: place things from `g_client_w` and `g_client_h`, never from fixed numbers, and run the UI tests with `--sizes`.
- Preserve theme colors, hover/pressed states and live-state reads (never cache toggle state without reading system state).
- Top bar order: preset, Save, Revert, mode selector, Settings, On. On is green when the processing is on and neutral when it is off. Red is only for clipping and recording.
- Tray icon states: green = EQ on, grayscale = EQ off, red dot overlay = recording (combined states supported).
- Tray menu: Open LightAPO, EQ Enabled, Auto clip, Presets submenu, Recorder submenu (Record/Stop, Pause/Resume, Auto level, Source, Recordings), Mixer, Settings, Quit. Presets, Recordings, Mixer and Settings open their page in the main window; there are no other windows. Tray left click shows a Windows notification with EQ On/Off and the active preset; right click opens the menu.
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
- Before finishing any UI change, capture and inspect a screenshot: check grid alignment, >= 8 px gutters, and that description, section headers, bodies, hints and status are distinguishable at a glance.
- **Accessibility**: every control of the main window goes on its page with `Ui::put()`, with a clear name. That one step gives it keyboard focus, screen reader support and UI tests. Marks without text (switches, checkboxes, radio buttons) need 3:1 contrast or more: use `g_theme.mark`.
- **Interaction direction**: mouse wheel up increases the value under the cursor (sliders/knobs) or scrolls lists toward the top; wheel down decreases the value or scrolls toward the end. Dragging up/right increases; scrollbar thumbs move down/right as the scroll offset grows. Never invert wheel, drag or scrollbar direction.

## Installer and Data Rules

- Never hardcode user directories, drive letters or absolute `C:\...` paths in runtime code. Use `%ProgramData%`, `%ProgramFiles%`, shell known folders, and repo-relative paths.
- Installer migrates legacy `%ProgramData%\LightEQ` files into `%ProgramData%\LightAPO` when present. Setup embeds all bundled public profiles and `default_config.txt`.
- Do not bundle personal presets or default to a personal profile; fall back to `Default`.
- Endpoint setup preserves/migrates endpoints that use Equalizer APO or LightAPO; Equalizer APO is optional, never a runtime dependency.
- `backup.json` must never restore Equalizer APO CLSIDs; uninstall sanitizes those values.
- Setup must overwrite `Uninstall.exe` on upgrades (`CopyFileW(..., FALSE)` semantics: FALSE overwrites).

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
- After code changes run `scripts\build.bat` and `build\test_engine.exe`; for UI/recorder changes also verify the affected flows manually or with controlled smoke tests.
- **Delivery is mandatory for every edit/fix/feature, not only releases:** install the new build over `%ProgramFiles%\LightAPO` (`scripts\release-local.ps1` or `LightAPO-Setup.exe`, accepting UAC), verify the installed `LightAPO.exe`/`LightAPO.dll` hashes match `build\`, and leave the installed `LightAPO.exe` open for the user to test. Leaving only `build\LightAPO.exe` or uninstalled artifacts is not a deliverable; if UAC/install is blocked, report plainly which version remains installed.
- When releasing: update `app_version.h`, run `release-local.ps1 -BackupDir <backup-dir>` (installs the same build locally), then commit/tag/push/publish with clean repo status.

## Memory

`docs\memory.md` is the shared floating memory for this repository, used as a short internal handoff between models, chats and sessions.

- Read `docs\memory.md` at the start of every task, after this file.
- After any meaningful change, merge, release, investigation or design decision, update `docs\memory.md` (newest entry first) with date, commit/tag, files touched, summary of the change, how it was verified and open follow-ups.
- Keep entries concise bullets; prune details that are no longer useful so the file stays short.
- Never put secrets, tokens, personal paths or machine-specific configuration in it.

## Skills

- `skills\lightapo-engineering\SKILL.md` - implementation and debugging guide for APO, GUI, recorder and installer changes.
- `skills\lightapo-release\SKILL.md` - version bump, packaging, backup and release checklist.
- `skills\lightapo-redesign\SKILL.md` - rules for the approved redesign (layout, equalizer modes, meter, devices, themes, weight limits). Design and plan are in `docs\redesign\`.
