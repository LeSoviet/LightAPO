---
name: lightapo-engineering
description: Work safely on LightAPO's APO DSP, Win32 GUI, recorder pipeline, Realtek backend and installer. Use when modifying recording, EQ, presets, tray behavior, setup/install scripts or fixing UI/audio bugs in LightAPO.
---

# LightAPO Engineering

## Start Here

1. Read `AGENTS.md` at repo root.
2. Identify the layer: APO/DSP (`src/apo`), common config/paths (`src/common`), GUI (`src/gui`), Realtek backend (`src/gui/rtk_audio.*`), installer (`src/setup`, `scripts/install.ps1`, `scripts/uninstall.ps1`).
3. Check existing contracts before changing them:
   - `LightEqConfig` text format and profile files in `resources/profiles/`.
   - `LightEqMeterShared` / `LightEqFlatShared` layout in `src/common/meter_shared.h`.
   - `recorder_save_folder_wide()` and `audio_recorder.h` API.

## Context Zoom (hard method)

- **Zoom in**: smallest repro, exact call site, verify locally. For
  well-localized defects only.
- **Zoom out**: before editing shared infrastructure (GUI text/gfx caches,
  format registry, `LightEqConfig`/shared-memory layouts, APO<->GUI state),
  enumerate every consumer and writer of the shared state and re-check
  invariants: never hold a pointer into a container across nested calls that
  can mutate it (swap/realloc — copy the value or re-fetch); cache keys must
  include every dimension that changes the artifact unless provably
  compensated at use; cached rasterized text must composite in the
  renderer's blending space (DirectWrite ClearType = linear light, sRGB
  transfer; gamma-space compositing produces rainbow fringes).
- Symptom in several surfaces at once ⇒ shared layer (zoom out); in exactly
  one place ⇒ zoom in. Full definition in the global rules and in
  `windows_tools\AGENTS.md`.
- Levels: N0 sample/line · N1 DSP block/GUI component · N2 pipeline
  (APO→GUI→config) · N3 global state/config/shared memory · N4 OS, audio
  driver, endpoint, hardware. Declare the level; one hypothesis + prediction
  at a time, cheapest refuting test first.
- Mandatory zoom-out triggers: 2 failed attempts at one level; a measurement
  contradicts the local code; the fix needs magic numbers/sleeps/special
  cases; works isolated, fails integrated; same symptom elsewhere; previous
  fix moved the problem. After 3 zoom-outs without progress, stop and hand
  over the log (discarded hypotheses + missing datum).
- APO profile: record OS build, endpoint, driver version, sample rate/bit
  depth/channels, buffer size and other installed APOs before theorizing.
  "No effect" ⇒ verify APO registration on the endpoint first (driver/Windows
  updates unregister it; exclusive/ASIO paths bypass it). Clicks/dropouts ⇒
  measure process time vs buffer duration and DPC latency at N4 before
  touching DSP math. Crashes ⇒ analyze the `audiodg.exe` dump, not the GUI.
  Group field failures by (OS + driver + device) to find the common factor;
  ship a consent-based diagnostic package without personal data. Every
  install change must be reversible without leaving the user silent.

## Common Tasks

### APO / EQ / meter

- `LightEqAPO::APOProcess` publishes the **pre-EQ** input with `publish_flat` before running the engine; keep this order.
- Meter peaks decay over 0.8 s in the APO; GUI `TIMER_METER` runs at 33 ms. Bars use fast smoothing; numeric dB text updates every 4 ticks (~132 ms) for readability.
- Auto-clip guard lowers `preamp_db` by 1 dB steps (~300 ms throttle) while `clip_tick` is fresh and writes `config.txt`.
- After changing the APO DLL, restart the audio service or rerun the setup; existing audio engine processes keep the old DLL loaded.

### GUI

- Main window is custom painted; all coordinates are logical 96 DPI values scaled by `g_scale`.
- Use existing helpers and theme fields; never hardcode colors unless matching an existing state pattern.
- When adding a clickable area, update all five places: paint/hover, `hit_test_and_begin_drag` or view mouse-down, `WM_MOUSEMOVE`, `WM_LBUTTONUP`, `WM_MOUSELEAVE`/`WM_CAPTURECHANGED` resets.
- Keep text labels short and English; avoid literal tutorial text in footers.
- Spacing: use the 4/8/12/16 px scale; >= 8 px between controls/buttons; scrollable lists keep a standardized 12 px between content and scrollbar (center scrollbars in their gutter; volume/EQ sliders are exempt); never crowd card edges.
- Text hierarchy: title (semibold largest, primary) > subtitle (small regular, secondary) > column/section headers (semibold, secondary/uppercase) > body/values (regular body, primary) > hints/metadata (small regular, secondary) > status feedback (small semibold, accent). Never render title, description, section header and status in the same style/color.
- Always inspect a screenshot of the changed window for spacing and text hierarchy before finishing.
- Interaction direction: wheel up increases slider/knob values or scrolls lists up; wheel down decreases or scrolls down; dragging up/right increases and scrollbars move down/right with increasing offset. Never invert wheel, drag or scroll direction.
- Strict colors and theme: no hardcoded button colors and no fixed green/red for actions. Positive/confirm/active controls (Save/OK, Play, Record, Bypass global on-off, auto-clip, selected toggles, active state labels) use `g_theme.accent` + `g_theme.on_accent`. Cancel/discard/negative controls (Ignore/discard, Pause, Stop) use the neutral `control`/`control_hover`/`control_pressed`/`control_border`/`text` pair. Green/red are only for meters, clipping/recording indicators and non-button marks; the meter palette (`Theme::green`/`yellow`/`red`) is derived in `load_theme()` by tinting the semantic colors with the current Windows accent, never hardcoded per window. Route theme changes through `Theme`/`g_theme` (mixer via `mixer_set_theme`) so light/dark and user accent stay consistent.
- Strict typography and icons: use only shared fonts (`g_font`, `g_small_font`, `g_small_bold_font`, `g_title_font`, `g_header_font`, `g_button_font`, `g_icon_font`) and the defined text hierarchy. Every button label in main, presets, recordings, prompts and mixer uses the same 13 px semibold button font (`g_button_font` / mixer `button_font`); fields/selectors keep body font. Use `g_icon_font` native glyphs (Segoe Fluent Icons, fallback Segoe MDL2 Assets; chevron down U+E70D, up U+E70E) drawn through `draw_text`/DirectWrite for chevrons, arrows and similar controls. No hand-drawn 1 px GDI chevrons or pixelated lines.
- Strict popup placement: dropdown/popup menus must anchor to the trigger control: `px()` the logical trigger rect, `ClientToScreen()`, left-align below with the standard 8 px logical gap, flip above only when the monitor work area is too small, and clamp horizontally to the work area. Never open at the cursor or at an unrelated/stale coordinate.
- Strict prompts and preset flow: prompt text uses the full inner width, centered horizontally and vertically, and the button group is centered; never keep off-center hard-coded rects. Selecting a preset or history snapshot in Presets closes that window and returns to main (Save/Discard are on main); preset rows only carry a `Delete` text button for user presets (hover/pressed fill with accent + on_accent; neutral when disabled), not Save/Rename. Header buttons (`Back`/`History`) copy the exact `draw_plain_button` style of `Source`/`Recordings`, text-only and centered (no custom icon buttons); do not duplicate Close when the native title bar closes the window. Mixer is a sub-window: author on the 960x824 canvas and scale uniformly via `kLayoutScale` into an 880x720 client so its close button is clearly separated from main's close button and cannot be misclicked.
- Presets window reads `g_profiles`/`g_profile`, reloads history via `list_history_files`, and reuses existing `action_*` functions.
- Recordings window uses per-row action hit-testing (Copy then Play/Stop), draggable scrollbar, wheel scrolling and playback through `recording_player.*` (Media Foundation `IMFSourceReader` PCM decode + `waveOut`); timer `1` resets Play/Stop when playback ends. Never use MCI `mpegvideo` for playback: it creates a visible video window for MP4 and hiding it causes a blink.

### Recorder

- Capture worker: `record_thread` in `src/gui/audio_recorder.cpp`; polling loop sleeps 10 ms, publishes visualizer peaks every 33 ms.
- Source modes: `RECORDER_SOURCE_MIC`, `RECORDER_SOURCE_STEREO`, `RECORDER_SOURCE_BOTH`.
- Stereo uses `FlatTap` (`flat.bin`) when active; only falls back to loopback when unavailable. `Apply EQ` explicitly records the default-output post-EQ loopback (event-driven, 50 ms buffer) instead of the flat tap.
- Recorder output is MP3 by default or MP4 (AAC + H.264 black frame) via the `Output` toggle; both use the Media Foundation SinkWriter audio path.
- Manual gains: `recorder_set_manual_gains(mic_db, stereo_db)`; moving either slider calls it and disables auto-level.
- Auto-level: reference is stereo envelope; mic only, clamped 0.2..8.0 gain, fast down/slow up, instantaneous RMS limiter.
- Stop saves MP3 automatically; tray stop additionally copies the file to clipboard and sends a native `Shell_NotifyIcon` notification.

### Installer / portable paths

- `src/common/config_format.cpp` resolves `%ProgramData%\LightAPO` with legacy fallback; never hardcode `C:\...`.
- `src/setup/setup.cpp` uses the custom themed installer UI (LightCleaner style, `ui_text.cpp`, `setup.manifest`). It resolves Program Files/ProgramData from environment; embeds all public profiles + default config; version comes from `app_version.h`. UI runs asInvoker; Install/Uninstall elevates with `--auto-install`/`--auto-uninstall` so the elevated process runs automatically and shows Done directly (never require a second click). Audio detection reads active `MMDevices\Audio\Render` endpoints (DeviceState=1) and friendly name/driver from Properties; the AUDIO OUTPUT card right-aligns the `OK`/`No output` status on the driver/hint line. Step 2 selects injection target; `--quiet`, `--remove-data`, `--extract`, `--wait-pid` remain supported. The app is launched unelevated only when the user clicks Finish on a successful Done page (closing Done with X does not launch; `--quiet`/unattended never launches).
- `scripts/install.ps1` accepts `-Target all|selected`, `-TargetEndpoint <GUID>`, `-NoDesktop`, `-NoStartMenu`; migrates legacy data, sets ACLs, registers APO and endpoints, restores/detaches non-target LightAPO endpoints in selected mode, validates GUIDs, persists target in `HKLM\SOFTWARE\LightAPO\InjectionTarget[Guid]`, and is embedded via `setup.rc`. Uninstall removes that key.
- When editing `install.ps1`/`uninstall.ps1`, rebuild because setup embeds the updated scripts.

## Verification Checklist

- **UI/style-only delivery:** build + tests, then launch `build\LightAPO.exe` (stop the previous GUI process first) and leave it open for inspection. Do **not** run setup/installer, APO driver reinjection or COM/endpoint registration for UI-only changes. Optionally replace only `%ProgramFiles%\LightAPO\LightAPO.exe` without reinstalling.
- **Real logic/runtime delivery:** when touching APO/DSP, COM/endpoint registration, installer/uninstaller/setup payload, audio paths/service behavior, run `scripts\release-local.ps1 -BackupDir <dir>` (accept UAC), verify installed `LightAPO.exe` and `LightAPO.dll` hashes match `build\`, and leave installed `LightAPO.exe` open. Releases/explicit requests always use this path.
- If UAC is declined, install fails or a check was skipped, report it plainly with the actual output and which build/version is running.
- `scripts\build.bat` → ends with `BUILD_OK`.
- `build\test_engine.exe` → exit 0.
- For COM/APO work: `build\test_com.exe` (offline processing and flat capture check; uses a temporary data folder).
- GUI smoke test: capture (`PrintWindow`) and inspect main, More, Microphone, Connectors, Presets, history view, Mixer and Recordings after UI changes; verify title, buttons, presets list, bypass/clip states, recorder order/status and pause/resume. For UI rules always read `skills\lightapo-ui\SKILL.md`.
- Installer smoke test: run `scripts\release-local.ps1 -BackupDir <dir>`; verify installed executable hash matches build and window title shows the expected version.
- Do not leave test recordings, test presets or test registry values behind.
