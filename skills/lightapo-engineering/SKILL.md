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
- Spacing: use the 4/8/12/16 px scale; >= 8 px between controls/buttons and between lists and scrollbars (center scrollbars in their gutter); never crowd card edges.
- Text hierarchy: title (semibold largest, primary) > subtitle (small regular, secondary) > column/section headers (semibold, secondary/uppercase) > body/values (regular body, primary) > hints/metadata (small regular, secondary) > status feedback (small semibold, accent). Never render title, description, section header and status in the same style/color.
- Always inspect a screenshot of the changed window for spacing and text hierarchy before finishing.
- Interaction direction: wheel up increases slider/knob values or scrolls lists up; wheel down decreases or scrolls down; dragging up/right increases and scrollbars move down/right with increasing offset. Never invert wheel, drag or scroll direction.
- Presets window reads `g_profiles`/`g_profile`, reloads history via `list_history_files`, and reuses existing `action_*` functions.
- Recordings window uses per-row action hit-testing (Copy then Play/Stop), draggable scrollbar, wheel scrolling and `MCI` playback; timer `1` resets Play/Stop when playback ends.

### Recorder

- Capture worker: `record_thread` in `src/gui/audio_recorder.cpp`; polling loop sleeps 10 ms, publishes visualizer peaks every 33 ms.
- Source modes: `RECORDER_SOURCE_MIC`, `RECORDER_SOURCE_STEREO`, `RECORDER_SOURCE_BOTH`.
- Stereo uses `FlatTap` (`flat.bin`) when active; only falls back to loopback when unavailable.
- Manual gains: `recorder_set_manual_gains(mic_db, stereo_db)`; moving either slider calls it and disables auto-level.
- Auto-level: reference is stereo envelope; mic only, clamped 0.2..8.0 gain, fast down/slow up, instantaneous RMS limiter.
- Stop saves MP3 automatically; tray stop additionally copies the file to clipboard and sends a native `Shell_NotifyIcon` notification.

### Installer / portable paths

- `src/common/config_format.cpp` resolves `%ProgramData%\LightAPO` with legacy fallback; never hardcode `C:\...`.
- `src/setup/setup.cpp` resolves Program Files/ProgramData from environment; setup embeds all public profiles + default config; version comes from `app_version.h`.
- `scripts/install.ps1` migrates legacy data, sets ACLs, registers APO and endpoints; it is embedded in the setup executable via `setup.rc`.
- When editing `install.ps1`/`uninstall.ps1`, rebuild because setup embeds the updated scripts.

## Verification Checklist

- **Delivery (every edit/fix/feature):** deploy the new build to `%ProgramFiles%\LightAPO` (run `scripts\release-local.ps1 -BackupDir <dir>` or the built `LightAPO-Setup.exe`, accepting UAC), verify the installed executable hash matches `build\LightAPO.exe`, and leave the installed `LightAPO.exe` running for the user to inspect. `build\LightAPO.exe` alone is not a deliverable; if UAC is blocked, report plainly which installed version remains.
- `scripts\build.bat` → ends with `BUILD_OK`.
- `build\test_engine.exe` → exit 0.
- For COM/APO work: `build\test_com.exe` (offline processing and flat capture check; uses a temporary data folder).
- GUI smoke test: launch the installed `%ProgramFiles%\LightAPO\LightAPO.exe`, verify title, buttons, presets list, bypass/clip states, recorder sources and pause/resume.
- Installer smoke test: run `scripts\release-local.ps1 -BackupDir <dir>`; verify installed executable hash matches build and window title shows the expected version.
- Do not leave test recordings, test presets or test registry values behind.
