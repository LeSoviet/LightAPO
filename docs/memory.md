# LightAPO - Floating Memory

Short internal handoff between models, chats and sessions. Newest entry first. Add date, commit/tag, files touched, summary, verification and open follow-ups. No secrets or machine-specific data.

Governance: this file is a non-normative log. Only the newest/current handoff entries are operative reading; older entries are history and may describe superseded behavior. Current truth lives in `AGENTS.md`, skills and code — promote any lasting invariant learned here into those files instead of leaving it only in an entry. When entries accumulate, archive superseded ones rather than leaving contradictions in place.

## 2026-12-25 - v1.4.1 release

- Released `v1.4.1` from `main`: idle-cost optimization — LightLink publishes only on serialized-state change with a 2 s heartbeat (stack buffer, no `WRITE_THROUGH`), GUI timers gated while hidden/not recording, mixer icon cache pruned for gone apps, APO meter publish throttled to 16 ms (~60 Hz) with stale GR publishing 0, and the main paint-cache experiment reverted (per-paint DC+bitmap; a long-lived DC broke fresh GDI+ curve/meter drawing).
- Files: `src/apo/LightAPO.cpp`, `src/gui/eq_gui.cpp`, `src/gui/lightlink.cpp`, `src/gui/mixer_window.cpp`, `AGENTS.md`, `src/common/app_version.h`, `src/setup/setup.manifest`, this file.
- Verified: `scripts\build.bat` BUILD_OK (setup VERSIONINFO 1.4.1), `build\test_engine.exe` exit 0, `build\test_com.exe` exit 0. Packaged locally without installing (no GUI launched, no UAC, installed copy untouched): `dist\LightAPO-v1.4.1-win64.zip` (3892448 bytes, SHA256 45e97342b3e4bba366f2536ea29526a3264ce0ba1e36e71aa19574a7ce5ffd8c) and `LightAPO-Setup.exe` (6340096 bytes, SHA256 426947706c3eb4ce434a047c5526bd2511a1a00408cb567cb06f24aa3feda7a8`) with `.sha256` files. Release assets published by the Release workflow on tag push (may be rebuilt/replaced by the workflow). Open follow-up: live check of paint/timers/meter and hub GR by the parent session; local install left on the previous build.

## 2026-12-25 - local release package prepared (not published): v1.4.0

- Files: `docs/memory.md` (this entry); artifacts under `build\qa-rel\LightAPO-1.4.0-local-20261225\`. Not committed, not published, no version bump.
- Packaged `LightAPO-v1.4.0-win64.zip` (3892241 bytes, SHA256 a3bae3c92251bb8dec5bf693d3fe2436009d65f19326735a3b5fee7e10f156f4) and `LightAPO-Setup.exe` (6340096 bytes, SHA256 397a48efe448a7caf03c2cb23beef296fc1f49327fdc2d45d90fb28d932d1d62) with `.sha256` files; zip entries `build\LightAPO.exe`/`build\LightAPO.dll` match the fresh build hashes/dates (2026-12-25 22:49).
- Verified (no GUI launched, no install/UAC, installed copy under Program Files untouched): `scripts\build.bat` -> `BUILD_OK`, `build\test_engine.exe` exit 0, `build\test_com.exe` exit 0. `release-local.ps1 -NoInstall` exists but was not run verbatim: its line 16 stops running `LightAPO` processes (one was running), so only its packaging/backup steps (lines 25-64) were replicated. Open follow-up: parent session decides install, version bump and publish.

## 2026-12-25 - audit fixes: meter publish 16 ms, stale GR publishes 0, LightLink heartbeat 2 s

- Files: `src/apo/LightAPO.cpp`, `src/gui/eq_gui.cpp`, `AGENTS.md`, this file. Not committed.
- Auto-clip margin: `publish_meter` throttle 33 ms (~30 Hz) -> 16 ms (~60 Hz) at `LightAPO.cpp:414`; silent-decayed early-return and plain-member peak/clip accumulation unchanged, still cheaper per block than the original every-block publish, detection delay now well inside the 250 ms stale window. No new alloc/lock/syscall in `APOProcess`.
- GR stale: `lightlink_publish_state()` (`eq_gui.cpp:5281`) now defaults `gr_db` to 0 and only reads the shared meter when fresh (`age < 250` ms); a stale meter (hidden + limiter, APO silent-decayed) publishes `gr_db=0` instead of the frozen `g_limiter_gr_db` fallback, which read as perpetual GR at the hub.
- Heartbeat: LightLink unchanged-state heartbeat 5000 ms -> 2000 ms (`eq_gui.cpp:5320`), inside the hub's 4000 ms TTL (was flapping in idle); `AGENTS.md` LightLink line updated to match.
- Verified (no GUI launched, no install/UAC, per task constraints): `scripts\build.bat` -> `BUILD_OK`, `build\test_engine.exe` exit 0, `build\test_com.exe` exit 0. Open follow-up: live hub/auto-clip check by the parent session; installed copy under Program Files left on the previous build.

## 2026-12-25 - paint cache reverted: long-lived DC broke fresh Gdiplus::Graphics (band curve/meters drew nothing)

- Files: `src/gui/eq_gui.cpp`, this file. Not committed.
- Regression: the entry below cached the `WM_PAINT` DC+bitmap. With a long-lived DC, the fresh `Gdiplus::Graphics` objects in `draw_band_card`/`draw_meter` drew nothing (EQ curve and meter bars flickered/vanished) while `fill_round` shapes and text rendered fine: two Graphics objects over one DC conflict. Reverted to a per-paint DC+bitmap (original code) with a do-not-cache comment; dropped `g_paint_*` globals and the `WM_DESTROY` cleanup. Do not re-cache the main paint surface without making every paint use the single `cached_graphics` object.
- Verified live: `scripts\build.bat` -> `BUILD_OK`, `test_engine`/`test_com` exit 0; installed build launched, PrintWindow capture inspected (curve, sliders, meters all draw).

## 2026-12-25 - idle optimization: LightLink on-change, gated timers, mixer icon cache, RT meter throttle

- Files: `src/gui/lightlink.cpp`, `src/gui/eq_gui.cpp`, `src/gui/mixer_window.cpp`, `src/apo/LightAPO.cpp`, `AGENTS.md`, this file. Not committed.
- LightLink (P0.1): `lightlink_publish` uses a stack buffer (no 16 KB malloc/free per publish) and drops `MOVEFILE_WRITE_THROUGH`; `lightlink_publish_state()` now publishes only when the serialized fields change, with a 5 s heartbeat while unchanged (cache updated only on publish success). `TIMER_LINK` 300 ms -> 1000 ms (poll + publish backstop; actions still publish immediately). `gr_db` is now read directly from the shared meter when fresh, since `TIMER_METER` can be stopped while hidden.
- Timers (P0.3): `set_ui_timers()` stops `TIMER_METER` when hidden unless Auto clip applies (`g_clip_guard && !limiter_enabled`, slow 200 ms kept < 250 ms clip freshness), and `TIMER_RECORDER` runs only while recording (unexpected-stop detection still works; rec meters are zeroed on stop paths in `finish_recording_ui`/timer handler instead of decaying). Re-armed on every clip/limiter change: `toggle_clip_guard`, `apply_auto_clip`, `tray_set_limiter_enabled`, `mixer_set_limiter`, external config reload, preset loads (`config_loaded`, `apply_auto_clip`) and recording start/stop. `TIMER_CONFIG_WATCH` 500 -> 1000 ms (`mixer_service` divisor 4 -> 2 keeps ~2 s). `audio_recorder.cpp` unchanged: gating the timer removes its idle `recorder_get_visualizer` mutex calls.
- Paint (P1.2): main `WM_PAINT` reuses a cached DC+bitmap (recreated on client-size change, freed in `WM_DESTROY`, clip wrapped in SaveDC/RestoreDC like the mixer) instead of allocating a full-client bitmap per paint. Deliberately not sized to `rcPaint`: `paint_all`/DirectWrite clip assume client coordinates, so rcPaint sizing would need a viewport-offset change that cannot be visually verified here.
- Mixer icons (P1.4): the function-local static bitmap cache moved to file-scope `g_icon_cache` with `clear_icon_cache()`/`erase_icon_cache_entry()`/`prune_stale_icons()`; the 1 s refresh prunes icons (+cache bitmaps) for apps no longer in the track list, and `WM_DESTROY` clears the cache, destroys icons and now also clears `g_win.colors`. Colors are not pruned on refresh: the stored value is the palette slot, and reusing a freed slot would recolor a surviving app.
- RT meter (P0.2): `publish_meter` still scans every block and detects clip per block, but accumulates peaks/clip tick in plain members and publishes the shared meter at ~30 Hz; silent-and-decayed blocks early-return with no atomics. No alloc/lock/syscall added (same `GetTickCount64` per block as before, `exp` now per publish). Safe because both GUI consumers poll at 33 ms (visible) / 200 ms (hidden Auto clip) and treat ticks older than 250 ms as stale, so the <=33 ms delay stays inside every freshness window; first publish after `open_meter` is immediate.
- Verified (no GUI launched, no install/UAC, per task constraints): `scripts\build.bat` -> `BUILD_OK`, `build\test_engine.exe` exit 0, `build\test_com.exe` exit 0. Open follow-up: live visual check of paint/timers/meter by the parent session; installed copy under Program Files left on the previous build.

## 2026-12-25 - v1.4.0 release

- Released `v1.4.0` from `main`: LightSuite hub integration — `--silent` startup mode (hidden, no tray icon until `show_window`), LightLink `gr_db`/`preset_index`/`preset_count` state, `preset_set` command, TONE mirror (`preamp_x100`/`bass_gain_x100`/`bass_freq` state, `preamp_set`/`bass_gain_set`/`bass_freq_set` commands with clamp/snap via `tray_slider_clamp_value`), `discard_changes`/`refresh` commands, and quick panel row order with "Open LightAPO" last. GUI only; APO DLL/setup logic untouched.
- Verified: `scripts\build.bat` BUILD_OK (setup VERSIONINFO 1.4.0), `test_engine.exe` exit 0, `test_com.exe` exit 0. No local install, installer run or live UI check during release (user working on the machine; parent session handles live testing). Release assets published by the Release workflow on tag push.

## 2026-12-25 - LightLink TONE mirror: preamp_x100/bass_gain_x100/bass_freq + *_set/discard_changes/refresh (GUI only)

- `src/gui/eq_gui.cpp`: `lightlink_publish_state()` also publishes `preamp_x100`/`bass_gain_x100` (x100 of the quick panel's `g_cfg` preamp/lowshelf gain) and `bass_freq` (Hz). New commands reuse panel actions exactly: `preamp_set`/`bass_gain_set`/`bass_freq_set` parse the int arg (dB*100 / Hz), clamp/snap via new `tray_slider_clamp_value` in `src/gui/tray_logic.h` (shared with `tray_slider_value`), then `quick_apply_tone_value` (extracted from `quick_apply_slider`; the wheel path reuses it too) marks dirty and saves via the normal debounce; invalid args ignored. `discard_changes` = panel Discard after Yes (`select_profile` on the active preset, only while unsaved); `refresh` = panel Refresh row (`quick_refresh`). APO DLL/setup untouched; installer not run.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine.exe`/`test_com.exe` exit 0 (new clamp/snap checks pass). Mailbox commands against `build\LightAPO.exe`: `preamp_set -350`/`bass_gain_set 450`/`bass_freq_set 120` reflected in `apo.state` and `config.txt`; `preamp_set -513` snapped to -525, invalid `abc` ignored, `bass_freq_set 9999` clamped to 200, `bass_gain_set 113` snapped to 125; `discard_changes` reverted to baseline with dirty=0, also with the main window hidden; `refresh` republished unchanged state. A +30 dB clamp probe was immediately lowered by the auto-clip guard (-1 dB/300 ms while clipping), so clamp evidence was re-run guard-safe. User tone values restored (preamp -5 dB, bass gain 8 dB, bass freq 70 Hz); fresh build left running. Not committed.

## 2026-12-25 - quick panel row order: Open LightAPO last (GUI only)

- `src/gui/eq_gui.cpp`: tray quick panel rows swapped so Refresh is first and "Open LightAPO" is the bottom row (suite-wide rule: bottom row = Open Light<app>); ids/glyphs/actions unchanged, layout/paint/hit-test stay index-consistent. `AGENTS.md` quick-panel description updated to match.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine.exe` and `test_com.exe` exit 0. Not committed; nothing launched.

## 2026-12-25 - LightLink gr_db / preset_index / preset_count / preset_set (GUI only)

- `src/gui/eq_gui.cpp`: `lightlink_publish_state()` also publishes `gr_db` (limiter gain reduction in tenths of dB, `lround(g_limiter_gr_db*10)` clamped to <=0, forced 0 when the limiter is disabled; `g_limiter_gr_db` is already 0 while the meter is inactive), `preset_index` (case-insensitive match of `g_profile` in `g_profiles`, -1 when none/custom) and `preset_count`. New `preset_set` command parses the zero-based index arg and calls `select_profile` with a copy of `g_profiles[idx]` (same path as preset menu rows / `quick_cycle_profile`); invalid or out-of-range args are ignored. Added `<cstdlib>` for `std::strtol`. APO DLL/setup/tests untouched; installer not run.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine.exe` and `test_com.exe` exit 0. Not committed; relaunch left to the parent session.

## 2026-12-25 - --silent startup mode (GUI only)

- `src/gui/eq_gui.cpp`: `--silent` parses next to `--minimized` in `WinMain` (`g_silent` global): starts hidden via the existing `start_hidden` path, skips `add_tray_icon` in `WM_CREATE` and on `TaskbarCreated` (update/notification paths already no-op without a tray icon), and `claim_single_instance` forwards no show for a silent second launch. LightLink now publishes `visible=0` while silent (`visible=1` otherwise); new `show_window` command routes to `tray_show_window`, whose `unsilence()` clears the flag, re-adds the tray icon and republishes. `WM_SHOW_EXISTING` (second-instance forward) also routes through `tray_show_window`. Normal startup unchanged when the flag is absent; closing afterwards follows the normal minimize-on-close/tray behavior. APO DLL/setup/tests untouched; installer not run.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine.exe` and `test_com.exe` exit 0. GUI relaunch left to the parent session; installed copy under Program Files left on the previous build. Not committed.

## 2026-12-25 - LightLink bus in the GUI

- Vendored `LightSuite` `lightlink.h`/`lightlink.c` (unchanged) as `src/gui/lightlink.h`/`lightlink.cpp` and added the cpp to the GUI exe target in `scripts/build.bat` only (APO DLL/setup/tests untouched).
- `src/gui/eq_gui.cpp`: `lightlink_init("apo")` early in `WinMain` after `rtk_audio_init` (silent on failure), new `TIMER_LINK` (300 ms) publishes `enabled/preset/dirty/limiter/auto_clip/recording/recording_paused/recording_seconds` and polls `cmd\apo\*.cmd`; publishes after user actions (`refresh_dirty`, EQ, limiter, auto clip, record, pause) and after each command. Handlers reuse quick panel/tray actions: `preset_next/prev` -> `quick_cycle_profile`, `toggle_eq`, `toggle_limiter` -> `tray_set_limiter_enabled`, `toggle_auto_clip`, `record_toggle` (no modal prompts via `show_prompts=false` on `toggle_recording`/`finish_recording_ui`), `record_pause_toggle`; ignored until main window exists, while a modal prompt disables it, or unknown.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine.exe` and `test_com.exe` exit 0. UI-only run of `build\LightAPO.exe`; state file created with expected fields; temp harness sent `preset_next`/`preset_prev`, `toggle_eq` x2, `toggle_limiter` x2, `toggle_auto_clip` x2, `record_pause_toggle` (idle, no effect), unknown command consumed; final state and `config.txt`/`working.txt`/`active_profile.txt` hashes match baseline, cmd dir empty. `record_toggle` not exercised at runtime (no real recording started). Installed copy under Program Files left on previous build; not committed.

## 2026-12-25 - v1.2.35 release

- Released `v1.2.35` from `main`: tray quick panel with TONE sliders (preamp, bass gain, bass frequency), custom LightCleaner-style setup/uninstaller (audio output check, injection target step 2, UAC auto-continue, Finish-only unelevated launch) and README/agent guide sync.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0, `test_installer.ps1` 9 PASS exit 0; `release-local.ps1 -NoInstall` packaged `LightAPO-Setup.exe` (SHA256 0b63a9ba54f8fae8136dacb68877d599020e0cc0f61af1ba2e0ce03f7eacebbe) and `LightAPO-v1.2.35-win64.zip` (SHA256 c66b6b2003314f550e4a81151ee89cee71825eaeb08535fd0175227759afe193); setup VERSIONINFO and manifest 1.2.35. Local install/relaunch left to the parent session.

## 2026-12-25 - quick panel tone sliders

- `src/gui/eq_gui.cpp`: tray quick panel gained a TONE section with Preamp, Bass gain and Bass freq sliders (drag/click track, mouse wheel over a slider, hover/pressed thumb) showing live values (`%.2f dB`, `%.2f dB`, `%.0f Hz`). Edits update `g_cfg`/`g_manual_preamp_db`, refresh dirty state and save via the normal debounce; `src/gui/tray_logic.h` adds testable `tray_slider_value()` mapping/clamping/snapping; `src/tests/test_engine.cpp` covers it.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0 (new tray slider checks pass), `test_com` exit 0. PrintWindow capture of the installed quick panel shows TONE section aligned (324x528 client). Scripted drags moved Preamp -5 -> -2 dB, Bass gain 8 -> 4 dB, Bass freq 70 -> 100 Hz; `working.txt`/`config.txt` updated and app saved them. Restored user settings afterwards and left installed app open.
- UI-only: `build\LightAPO.exe` copied over installed exe (hash match); setup/APO/DLL untouched. Not committed or released.

## 2026-12-25 - setup Finish launch and audio card status alignment

- `src/setup/setup.cpp`: install no longer launches the app inside `perform_install`; `SetupState` tracks `install_ok`/`launch_done` and the Done page launches `launch_installed_app()` only on the Finish click when the install succeeded and `opt_launch` is set. Closing Done with X skips launch; UninstallDone Close never launches. `--quiet`/unattended still never launches (no Done page). `--auto-install` elevated continuation still auto-runs and lands on Done, waiting for Finish. `launch_installed_app` grants foreground (`AllowSetForegroundWindow(ASFW_ANY)` plus launched pid) and sets `STARTF_USESHOWWINDOW`/`SW_SHOWNORMAL`; explorer.exe fallback kept for unelevated launch.
- AUDIO OUTPUT card: status (`✓ OK` / `⚠ No output`) moved from the header row to the right end of the driver/hint (third) row, width measured via GDI helper and reserved from the metadata text rect to avoid overlap.
- Files: `src/setup/setup.cpp`, `AGENTS.md`, `README.md`, `skills/lightapo-engineering/SKILL.md`, `skills/lightapo-release/SKILL.md`, `docs/memory.md`.
- Verified: `scripts\build.bat` BUILD_OK; `test_engine` exit 0 (all PASS); `test_com` exit 0; `test_installer.ps1` 9 PASS exit 0. PrintWindow light capture of install page shows OK right-aligned on the driver line. Real built setup `--auto-install` non-admin reached Done failure page with Finish, Finish click exited with no LightAPO launch and installed process untouched. Sandbox test build (temp copy with temp install dir + simulated success, non-admin) verified Done shows Finish, 0 launches before Finish, 1 launch on Finish via explorer fallback, 0 launches on Done X-close, 0 launches with `--no-launch`. Foreground/real UAC success and dark theme capture not verified (non-admin shell, automated click did not own foreground). Setup hash: build\LightAPO-Setup.exe SHA256 0ff1826fac0fc4f6e7d112cffd9bfdee00b3f403dadcae172bec5862fad1b356.
- Not committed, not released; no real install/uninstall performed; installed copy untouched.

## 2026-12-25 - LightCleaner-style setup, audio detection and injection target

- Replaced `src/setup/setup.cpp` with a self-contained LightCleaner-style themed installer/uninstaller (`LightAPO.Setup`, 560x396 logical, `ui_text.cpp` DirectWrite + GDI+ shapes, `setup.manifest` asInvoker, DWM rounded/dark title bar, app icon tile). Install page: title/subtitle, install-location row, Desktop/Start Menu/Launch checkboxes, Cancel/Install, plus live **AUDIO OUTPUT** card detecting active MMDevices render endpoints (`DeviceState=1`) and friendly name/driver with OK / No output status. Step 2 (same window) selects **Injection target**: All playback devices vs Selected output device, with scrollable active-device radio list; saved target preloaded from `HKLM\SOFTWARE\LightAPO`.
- Elevation auto-continuation: Install/Uninstall elevates with internal `--auto-install` / `--auto-uninstall`; the elevated process starts the action immediately (no second Install click) and shows the custom Busy → Done/result page directly. Uninstall uses custom confirmation with optional remove-data checkbox; installed `Uninstall.exe` copies itself to a secure temp exe with `--wait-pid`/`--self-delete` and auto-runs. `--quiet`, `--remove-data`, `--extract`, `--wait-pid` preserved.
- `scripts/install.ps1`: new `-Target all|selected`, `-TargetEndpoint <GUID>`, `-NoDesktop`, `-NoStartMenu`; selected mode validates GUID, configures only that endpoint, restores/detaches other LightAPO-managed endpoints from `backup.json`, throws if the target is missing; persists target in `HKLM\SOFTWARE\LightAPO\InjectionTarget` / `InjectionTargetGuid`. `uninstall.ps1` removes that key. `scripts/build.bat` setup target now compiles `ui_text.cpp` and links gdiplus/dwrite.
- Files: `src/setup/setup.cpp`, `src/setup/setup.rc`, `src/setup/setup.manifest`, `scripts/build.bat`, `scripts/install.ps1`, `scripts/uninstall.ps1`, `src/tests/test_installer.ps1`, `AGENTS.md`, `README.md`, `skills/lightapo-engineering/SKILL.md`, `skills/lightapo-release/SKILL.md`, `docs/memory.md`.
- Verified: `scripts\build.bat` BUILD_OK; `test_engine` 227 PASS / 0 FAIL exit 0; `test_com` exit 0; `test_installer.ps1` 9 PASS exit 0 (including GUID validation); install/uninstall scripts parse cleanly; invalid target/GUID rejected before admin check; `--extract` payload verified. PrintWindow captures inspected for install page (real hardware: Speakers / Realtek(R) Audio / 1 active playback device / OK), target all, target selected, Back navigation, uninstall page and remove-data toggle. Auto-continuation path launched with `--auto-install` non-elevated reached the Done page without any click (failed at secure temp extraction as expected for non-admin, confirming the automatic run/result page); real UAC success/install/uninstall not run because shell is non-admin and it would modify the system. Setup hash: build\LightAPO-Setup.exe SHA256 55007aa367d6423ce9fa70e9d7c2d57dfaa75edcc776926fc50726a2a445a146.
- Not committed, not released; installed copy remains previous build; no real install/uninstall performed.

## 2026-12-25 - tray quick panel

- Added the compact custom tray quick panel (`LightAPOTrayFlyout`, 324 logical px wide) matching the LightMonitor pattern: single left click opens it after the standard double-click delay; double click opens the main window; right click opens the tray menu with a checked "Show quick panel" item (`HKCU\Software\LightAPO\TrayMiniLayout`, default 1) + separator, keeping the existing tray items and quitting only from the tray menu. When the toggle is off left click does nothing (no notification).
- Panel content: header with accent icon tile, name, version and compact EQ/recording status; EQ On/Bypassed button; preset previous/next chevrons with unsaved `*`; Auto clip switch; Record/Stop and Pause/Resume; Discard changes with inline "Are you sure? [Yes] [No]" (No/Escape cancels, Yes reloads active preset); Open LightAPO and Refresh rows. Opening the panel never shows the main window; anchored bottom-right of the anchor monitor work area with an 8 px scaled margin, clamped and scrollable when short. Closes on outside click (any mouse button), deactivation, capture loss, Escape and WM_CLOSE; 200 ms watchdog, double-open guard, close handlers armed after show/focus.
- Files: `src/gui/eq_gui.cpp`, `src/gui/tray.cpp`, `src/gui/tray.h`, `src/gui/tray_logic.h`, `src/tests/test_engine.cpp`, `AGENTS.md`, `README.md`, `docs/memory.md`.
- Verified: `scripts\build.bat` BUILD_OK; `test_engine` 227 PASS / 0 FAIL exit 0; `test_com` exit 0. UI-only: launched `build\LightAPO.exe` (installed copy untouched). PrintWindow capture inspected in light theme; smoke-tested single click open with main hidden, double click restores main, right-click menu checked/unchecked toggle persisted and restored, click outside/deactivate/capture loss/Escape/WM_CLOSE close, inline confirm Yes/No/Escape, and left click does nothing with toggle off.
- Not committed, not released; installed `%ProgramFiles%\LightAPO\LightAPO.exe` remains previous build until next install/release.

## 2026-12-24 - local install flow check

- Verified the full local install flow (setup -> shortcuts on Desktop and Start menu, HKLM Uninstall entry 1.2.34, endpoints configured, presets in ProgramData kept, installed LightAPO.exe hash matches build, app relaunched).
- Note: invoking `release-local.ps1` elevated with a relative `-File` path silently does nothing (elevated process starts in System32); pass an absolute path.

## 2026-12-24 - v1.2.34 release

- Released `v1.2.34` from `main`: Mixer app list uses a vertical scrollbar on the right with 12 px gutter; rows narrowed to keep alignment.
- Verified: `release-local.ps1` BUILD_OK + test_engine exit 0, test_com exit 0, installed LightAPO.exe hash matches build, title/uninstall 1.2.34.

## 2026-12-24 - Mixer vertical app-list scrollbar

- Mixer app list scrollbar is now vertical on the right side of the Applications card (`src/gui/mixer_window.cpp`: 8 px track at x=924..932, y=130..510, 12 px gutter from rows ending at 912). Rows narrowed from 904 to 884 and volume/pan sliders/values shifted left to keep the gutter. Drag/track clicks map vertical y to scroll offset; wheel still scrolls the list.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine.exe`/`test_com.exe` exit 0, PrintWindow capture with 6 sessions (temporary test tone) showed vertical thumb, wheel scrolled to the 6th app, track click scrolled back to top; test session killed and working state restored, build `LightAPO.exe` relaunched and left open.

## 2026-12-23 - v1.2.33 release

- Released `v1.2.33` from `main`: recordings play through Media Foundation + waveOut without any video window (replaces MCI `mpegvideo`), and unsaved working state (`working.txt`) is restored on startup while staying marked unsaved against the active preset.
- Verified: `release-local.ps1` BUILD_OK + test_engine exit 0, test_com exit 0, installed hash matches build, title/uninstall 1.2.33. Release assets published by the Release workflow on tag push.

## 2026-12-23 - unsaved working state survives restart

- Startup (`src/gui/eq_gui.cpp`) always replaced the live config with the active preset file, losing unsaved edits on close/reopen. Added `%ProgramData%\LightAPO\working.txt` (`lighteq_working_path()` in `src/common/config_format.*`), written atomically by `save_working_state()` on every config/working change (EQ/limiter/bypass/mixer/auto clip/startup): full live state including manual preamp, auto clip and mixer section (even while bypassed). Mixer edits now schedule a save regardless of preset scope; external config reload and auto clip toggle also persist.
- WinMain restores `working.txt` as live state when present (migrating otherwise from config.txt/profile), applies its mixer, then builds the dirty baseline from the saved preset (`capture_profile_baseline`, limiter/clip/mixer absence fallbacks) and calls `refresh_dirty` so unsaved edits reopen with `*` and Save/Ignore. `config.txt` still drives the APO and keeps its format.
- Verified with isolated ProgramData smoke: edited preamp from 0 to -15 via window message, `working.txt` and `config.txt` updated, killed and relaunched, -15 restored while preset file stayed 0, screenshot shows `Test *` + Save/Ignore. Build BUILD_OK, test_engine/test_com exit 0.
- Files: `src/common/config_format.*`, `src/gui/eq_gui.cpp`, `docs/memory.md`.
- Not committed; installed exe updated with same build and opened.

## 2026-12-23 - Media Foundation playback for recordings (no video window)

- Replaced MCI `mpegvideo` playback (which opened a black video window for MP4; hiding it before play was ignored and hiding after play blinked) with `src/gui/recording_player.{h,cpp}`: worker thread uses Media Foundation `IMFSourceReader` (audio stream only, output PCM 16-bit stereo 44.1 kHz) and `waveOut` event-driven buffers; stop sets a flag, resets waveOut and joins. `recordings_window.cpp` now calls `recording_player_start/stop/is_playing`; `scripts/build.bat` includes the new file.
- Verified with standalone harness on MP3 and MP4 files: start succeeds (~80 ms), plays in real time, finishes at end or stops cleanly, zero MCI windows created. Build BUILD_OK, test_engine/test_com exit 0.
- Files: `src/gui/recording_player.*`, `src/gui/recordings_window.cpp`, `scripts/build.bat`, `AGENTS.md`, `skills/lightapo-engineering/SKILL.md`, `docs/memory.md`.
- Not committed; installed exe updated with the same build (no APO/driver reinstall needed).

## 2026-12-23 - v1.2.32 release

- Released `v1.2.32` from `main`: event-driven 50 ms WASAPI loopback capture (Apply EQ crackle fix); MP3/MP4 output (MP4 = AAC + H.264 black frame for X/Twitter) and Recorder setup window replacing Source popup (source triple switch, Application audio selector, auto-level default off, Apply EQ, output format; embedded with `Open windows inside the main window`, Settings row styling, source mapping fixed); dropdown toggle fix (no reopen on dismiss click); main Recorder centered Record/timer/Pause; Setup label without ellipsis; README Features rewritten for current app.
- Verified: `release-local.ps1` build + `test_engine` exit 0, `test_com` exit 0, installed hashes match build, installed title/uninstall v1.2.32, release workflow publishes assets.

## 2026-12-23 - README feature refresh

- Rewrote `README.md` Features to match the current app in user-facing terms: scoped presets + snapshots + Save/Discard behavior, auto clip vs manual preamp, mixer preset state + limiter, Recorder setup window (Source triple switch, Application audio, Auto-level default off, Apply EQ, MP3/MP4 output), Recent recordings, Settings page (Preset contents scope, merged Updates & diagnostics, embedded windows) and tray. Kept Download/Compatibility/Building sections unchanged.

## 2026-12-23 - Recorder setup window

- Replaced the Recorder `Source` popup with a `Setup` button that opens `Recorder setup` (`src/gui/recorder_setup_window.cpp/.h`, title distinct from app Settings): source triple segmented switch (`Stereo mix | Microphone | Stereo mix + Microphone`), anchored Application audio selector, Auto-level switch, Apply EQ switch and MP3/MP4 Output format segmented selector; footer shows status/hint; controls disabled while recording; popup menu anchored under the app selector. Source mapping fixed to actual `RECORDER_SOURCE_*` values so Microphone-only works.
- Dropdown toggle behavior fixed app-wide: `show_anchored_popup_menu` and Recorder setup app menu ignore reopening within 250 ms after a menu closes, so clicking the trigger again (or the dismiss click) closes the menu instead of reopening; setup app menu opens on mouse-up like other controls.
- Window is top-level centered on main by default (560x476) and an embedded child (960x824 full-width layout) when Settings `EmbeddedWindows` is on; added to `embedded_child_hwnd()` so main suppresses paint/input while open and repaints on close; theme changes invalidate it.
- Styling copies the Settings page: Source block like Preset contents (small label, body, hint + triple segmented switch with 30/30/40 segment widths so `Stereo mix + Microphone` has air; side-by-side when embedded, stacked full-width in the 560 window), then 50 px rows in one card (x28..win-28, label x44 +7 body, desc +27 small secondary, separators x44..win-40), switches at win-80, selector for Application audio, MP3/MP4 segmented control right-aligned on the Output format row; no oversized controls.
- Main Recorder card restored roomy layout (text width 220, Record/timer/Pause centered in the 928 px card: 272..402 / 410..550 / 558..688 so the timer center is the card center x=480, same row center y=650; sliders/meters back to original spacing) with `Recordings` / `Setup` on the right; `Apply EQ`/`Output` moved into the window.
- Files: `src/gui/recorder_setup_window.*`, `src/gui/eq_gui.cpp`, `scripts/build.bat`, `AGENTS.md`, `skills/lightapo-ui/SKILL.md`.
- Verified: BUILD_OK, test_engine/test_com exit 0, PrintWindow captures of embedded Recorder setup (full width, 960x824) and main after embedded Close; not yet reinstalled locally (UI-only change; build exe opened).

## 2026-12-23 - recorder MP4 output option

- Recorder: `Apply EQ` and new `Output: MP3/MP4` button stacked left of Record (Apply EQ top, Output below; both disabled while recording, `RecorderMp4` registry default off, MP4 accent when on). MP3 remains default. Recorder text column widened to 200 px and Apply EQ/Output/Record/timer/Pause shifted right 60 px so the saved filename is not cramped.
- MP4 path in `audio_recorder.cpp`: Media Foundation MPEG4 SinkWriter with AAC 44.1 kHz stereo 128 kbps + H.264 320x180 RGB32 black frames at 5 fps (video written on timeline from audio frames, tail < 0.2 s) so X/Twitter accepts the file; same PCM audio path and recording loop as MP3. Verified via standalone recorder harness: MP4 has h264+aac tracks, 27 KB for 1.4 s; MP3 still 128 kbps 44.1 stereo.
- Recordings window lists `*.mp3` and `*.mp4`; MCI `mpegvideo` opens/plays MP4; copy status generic. README/AGENTS updated.
- Not committed/released; installed build still v1.2.31 without this change until next install.

## 2026-12-23 - idempotent release workflow

- `.github/workflows/release.yml`: publish step now checks `gh release list`; if the tag release already exists it runs `gh release upload ... --clobber`, otherwise `gh release create ... --title ... --generate-notes`. Fixes workflow failure when a release was created locally before the tag-triggered workflow ran (v1.2.30/v1.2.31). Release skill updated: tag push triggers the workflow; workflow assets replace local ones idempotently.

## 2026-12-23 - v1.2.31 release

- Released `v1.2.31` from `main`: preset scope switch (`EQ | EQ + Mixer | EQ + Mixer + Limiter`) with auto clip in every preset, full-file loading, mixer section with pending apps; global dirty tracking vs saved preset baseline (reverting a control clears Save/Ignore) and separate manual preamp vs auto-clip attenuation; mixer Output dBFS matches main cadence/smoothing; recorder `Apply EQ` loopback recording with event-driven 50 ms capture buffer (crackle fix), auto-level default off; Settings Updates & diagnostics merged card; setup success popup only on first install and Start menu shortcut; bundled default profiles clip on / limiter off.
- Verified: `release-local.ps1` build + `test_engine` exit 0, `test_com` exit 0, installed hashes match build, installed title v1.2.31, uninstall version 1.2.31, PrintWindow captures reviewed. Release assets published.

## 2026-12-23 - preset contents scope, auto clip in presets, Settings layout

- Settings page: Updates and Diagnostics merged into one card with both buttons on the same row; new `Preset contents` card with a 3-way segmented switch `EQ | EQ + Mixer | EQ + Mixer + Limiter`, persisted as `HKCU\Software\LightAPO\PresetScope` (default 1 = EQ + Mixer).
- Preset scope governs Save only: left writes EQ + auto clip; center adds mixer Applications (per-app volume, pan, user mute; no solo) and Output master volume; right adds limiter. Loading always applies every section stored in the file; files without limiter keys keep the live limiter. Auto clip (`auto_clip`) belongs to the EQ: stored in every preset/snapshot, applied on load/startup, toggling it marks the preset unsaved, defaults on, and bundled default profiles without the key load with clip on. Recorder auto-level defaults off (not stored in presets).
- Preset format: optional `auto_clip`, `limiter_*` (presence tracked), `preset_mixer`, `master_volume`, `mixer_app=<exe>|<vol>|<pan>|<muted>` (lower-case exe basename or `system`). Mixer entries for apps not running stay pending until they appear (`mixer_service`/refresh). Mixer edits mark unsaved from center scope up; limiter edits only in full scope.
- Setup: `src/setup/setup.cpp` shows the success/shortcut MessageBox only on a first install; upgrades/reinstalls relaunch the app without the confirmation popup. `scripts/install.ps1` creates a LightAPO shortcut on the desktop and in the Start menu (Programs); `scripts/uninstall.ps1` removes both.
- Mixer Output dBFS now uses the main window smoothing (0.5 attack / 0.965 decay), 4-tick numeric refresh and -inf threshold, with cached text formatting; meter bars stay at 33 ms.
- Recorder: new `Apply EQ` on/off button under the timer (accent when on, `RecorderStereoEq` registry, default off). Off = flat APO tap as before; on = stereo mix records default-output loopback post-EQ (`StereoSource::open(use_eq)` bypasses `flat.bin`). Disabled while recording; `REC`/`PAUSED` sits closer to the timer; slider/meter block moved down to fit the button.
- Fix loopback crackle with Apply EQ: WASAPI loopback now uses `AUDCLNT_STREAMFLAGS_EVENTCALLBACK` with a 50 ms buffer and the recorder loop waits on the capture event (10 ms timeout) instead of `Sleep(10)` (~15 ms), which was overrunning the small default loopback buffer. Flat tap path unchanged.
- Dirty/preset icons now compare live state against a clean baseline (EQ, clip, mixer master/apps, limiter by current scope) instead of a sticky flag, so returning a control to its saved value hides Save/Ignore everywhere (main, clip, mixer, limiter, tray). Baseline resets on preset load/save/startup/delete fallback; snapshot load is dirty only when it differs from the saved preset; `MixerSessions::matches_preset` compares in-memory tracks/master without re-enumerating sessions.
- Auto clip vs manual preamp: `g_manual_preamp_db` holds the user setting (preset save + dirty baseline); anti clip only lowers live `g_cfg.preamp_db` for the engine/config, so its automatic reductions do not dirty the preset or overwrite the manual preamp on save. Turning CLIP off restores the manual preamp; manual drag/wheel and preset/snapshot loads sync the manual value.
- Files: `src/common/config_format.*`, `src/gui/mixer_sessions.*`, `src/gui/mixer_window.*`, `src/gui/presets_window.*`, `src/gui/eq_gui.cpp`, `src/gui/diagnostics_logic.h`, `src/setup/setup.cpp`, `resources/profiles/*.txt`, `src/tests/test_engine.cpp`, `skills/lightapo-ui/SKILL.md`.
- Verified: BUILD_OK, test_engine/test_com exit 0, PrintWindow capture of Settings (new labels + click status/registry), release-local install hash matches build/exe/dll, installed app open. Not committed/released.

## 2026-12-23 - v1.2.30 release

- Released `v1.2.30` from `main` (commit `919ae01`): embedded-windows Settings toggle (Presets/Recordings/Mixer as full-client child windows, embedded Presets shows Snapshots below), History→Snapshots rename, native Windows icons (SIID_AUDIOFILES presets, MP3 file icon recordings), Mixer exact-fit/centered canvas + taller header/rows + centered opening, unified page headers, Settings rename + subtitle, 12 px scrollbar gutters, flicker fixes. Verified: `release-local.ps1` BUILD_OK + tests, installed hash matches build, installed title/uninstall version 1.2.30, GitHub release assets published, repo clean.

## 2026-12-23 - presets Close + Snapshots rename, star rows, vertical centering, mixer subtitle

- `presets_window.cpp`: header now `Snapshots`/`Back` (512..624) plus explicit `Close` (632..696, `preset_close_hit`) in both views; user-visible "History" renamed to standard `Snapshots` (title, button, footer, status, profile menu in `eq_gui.cpp`); default-preset and snapshot rows use star U+E734 (was document/clock); snapshots view restyled (group headers as tinted strips with accent bar, entry-only count in title, star in accent on hover).
- `ui_text.cpp`: vertically centered text (`DT_VCENTER`: buttons, feedback, hints) nudged down ~10% of font size (1-3 px) in the DirectWrite draw so Segoe glyphs sit optically centered; fixes History/Back and Recordings Close appearing high.
- `mixer_window.cpp`: header subtitle moved below the title, left-aligned, like the other windows (was right-aligned on the title line).
- Follow-up: presets header buttons (`Snapshots`/`Back` + `Close`) lowered to y=23..53 so they sit centered in the 6..70 header card (`preset_close_hit` + test updated).
- Correction: Presets/Snapshots `Close` button removed again (single nav button restored at 592..696, y=23..53; `preset_close_hit` + its test removed) and the `ui_text_draw` vertical nudge reverted — it made button texts sit slightly low in every window.
- Mixer header matches Presets proportions: card 58->72 tall (`kHeaderH`, screen size ≈ other windows after the 0.8738 canvas scale), title y+4 h=34 / subtitle y+44, header buttons centered at y=26..58, apps card y=90.
- Mixer canvas now centered in the client (`layout_off_x/y` in `px`/`py`/`logical_x`/`logical_y`/`setup`): the uniformly scaled 960x824 canvas left a ~41px empty strip at right, shifting all content left. App rows taller/airier: rowH 66, pitch 76, 5 visible, internals/hit zones moved accordingly. Verified by capture (symmetric margins) and hover pixel check on Mixer Close.
- Preset selector stretches when Save/Ignore are hidden (no unsaved edits): Mixer (`mixer_profile_r()`, to Close-8) and main window (`profile_r()`, to Settings-8); draw, hit test, popup anchor and hover invalidation all use the effective right edge.
- Save/Ignore appearance animations (fade trial, then push trial) were both removed at user request; buttons appear instantly at their fixed rects in main + Mixer, selector stretch remains binary.
- Mixer initial placement now centers on the main window like Presets/Recordings (work-area fallback when main is in the tray, clamped to the work area); verified center delta (0,0) vs main.
- Settings toggle `EmbeddedWindows` (default off = separate windows): Presets/Recordings/Mixer run as full-client child windows inside main with stretched layouts (Mixer canvas at 1:1; Recordings 13 rows; embedded Presets = two preset columns on top (8 rows) plus a full-width Snapshots panel below (5 rows), no Snapshots/Back button — Close only); `embedded_child_hwnd()` suppresses main paint/input/meter invalidations while one is open (flicker fix) and the timer poll repaints on close. Embedded Presets shows a Close button (top-level has none). Recordings rows show the native system .mp3 file icon (`SHGetFileInfoW`, cached HICON, drawn at 32 px) and preset/snapshot rows the native `SIID_AUDIOFILES` stock icon via `DrawIconEx` (Fluent glyph variants E9E9/E8D6 were tried and reverted at user request — they rendered poorly). Verified with screen captures of all three embedded + programmatic child/close checks; default mode unchanged.
- Embedded flicker on Mixer->Presets fixed: Presets opened from the Mixer is parented to main (not nested under the Mixer, whose 33 ms repaints stomped its pixels), raised with `HWND_TOP` (siblings stack first-created-on-top, so the Mixer used to cover it and steal its Close clicks), all embedded parents use `WS_CLIPCHILDREN`, and the main poll only repaints when an embedded window appears/disappears entirely, not on Mixer<->Presets swaps. Verified: transition closes Presets only, Mixer intact underneath.
- Scrollable-list gutter standardized at 12 px content-to-scrollbar (Presets columns 296 wide, Snapshots 652, Recordings scrollbar x=528; Mixer horizontal track already 22 px below rows); volume/EQ sliders exempt. Page headers (Settings/Microphone/Connectors) unified to the Presets geometry (card 6..70, title 8..42, subtitle 42..58, Back 23..53) with sub-page content shifted +6; More renamed to Settings (button, header with subtitle, tray item).
- Rules updated (`AGENTS.md`, `skills/lightapo-ui/SKILL.md`).
- Verified: BUILD_OK, `test_engine`/`test_com` exit 0; PrintWindow captures of Presets, Snapshots, Mixer and Recordings inspected; presets `Close` click verified to close the window. UI-only delivery: `build\LightAPO.exe` left open, no install. Not committed/released.

## 2026-12-23 - UI-only workflow and UI skill

- Rules (`AGENTS.md`, workspace `AGENTS.md`, `skills/lightapo-engineering/SKILL.md`): UI/style-only changes build + test and launch `build\LightAPO.exe` for inspection without setup/driver/COM reinstall; full `release-local.ps1` only for real logic/runtime changes, releases or explicit requests.
- Added `skills/lightapo-ui/SKILL.md` consolidating all UI/style feedback and the visual verification workflow (PrintWindow captures of every window).
- No code changes; no install needed.

## 2026-12-23 - recorder status above timer

- `eq_gui.cpp`: REC/PAUSED status moved from beside the Recorder label to a centered line above the recording timer (`kRecTimerX`, `kRecTimerY-20`), using small semibold status font.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - limiter rows vertical centering

- `mixer_window.cpp`: Limiter section rows now share explicit vertical centers (Ceiling +64, Lookahead +104, Release +146, Gain reduction +188) so labels, buttons and slider tracks align horizontally.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - recorder layout order and 13 px button font

- `eq_gui.cpp`: recorder buttons ordered Record, timer, Pause; right columns swapped so Recordings is on top and Source below. Button font raised to 13 px semibold.
- `mixer_window.cpp`: button font raised to 13 px semibold to match.
- Rules updated in `AGENTS.md` and skill.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - recordings window restyle

- `recordings_window.cpp/.h`, `recordings_window_logic.h`, tests: Recent recordings now uses the same header card + content card layout as Presets (card title/subtitle, card Close, flat list rows with separators, 8 px scrollbar gutter, status/footer line in accent), row Copy/Play hit rects updated (Copy 368..424, Play 432..508).
- `mixer_window.cpp`: fonts use `client_px` (DPI only, not `kLayoutScale`) so the smaller mixer keeps full-size typography; body font 14 px to match main.
- `eq_gui.cpp`: More > Diagnostics card reflowed to the same label/body hierarchy as Updates; `presets_window.cpp` history footer hint adjusted.
- Visually inspected main, More, Microphone, Connectors, Presets, inline history, Mixer and Recordings.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - mixer size and remaining button fonts

- `eq_gui.cpp`: More, Mixer and page Back buttons now also use `g_button_font` (missed earlier); all main buttons unified.
- `mixer_window.cpp`: canvas scaled to 880x720 (`kLayoutScale` 0.8738) so its close button is clearly away from main's close button.
- Visually inspected main, presets, inline history and mixer via window capture; updated rules/memory.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - unified button typography, mixer size, delete hover

- `eq_gui.cpp`: added `g_button_font` (12 px semibold Segoe UI Variable Text, same as mixer Close); all main/prompt/plain/action buttons and preset Delete use it. Exposed via `PresetsHost::button_font`.
- `presets_window.cpp`: row Delete text button paints with accent fill + on_accent text on hover/press, neutral disabled.
- `mixer_window.cpp`: author layout on 960x824 canvas but scale by `kLayoutScale` (0.9612) into a 928x792 client, with `client_px` for actual window frame; fonts/drawing/hit tests all scale consistently.
- Rules updated in `AGENTS.md` and skill.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - presets header buttons and delete text button

- `presets_window.cpp`: `Back` and `History` header buttons now use the shared `plain_button` style (text-only, centered) like `Source`/`Recordings`; removed custom icon header button helper. Preset row Delete is now a text button ("Delete") instead of an icon; disabled on Default.
- Rules updated in `AGENTS.md` and skill.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - prompt centering and preset flow cleanup

- `eq_gui.cpp`: prompt dialog content/buttons now centered (`x=26,w=368`; two-button group centered at 121..299; alert OK at 168..252; message vertically centered); edit field aligned to the same inner width.
- `presets_window.cpp/.h`, `presets_logic.h`, tests: preset rows keep only the Delete icon (user presets; Save/Rename removed from rows; host save_named/rename_named removed). Selecting a preset or history snapshot closes Presets and returns to main, where Save/Discard live. Header Back/History labels centered; inline history + top-right Back maintained.
- Rules updated in `AGENTS.md` and skill for centered prompts and preset flow.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - presets row actions and history header back

- `presets_window.cpp`, `eq_gui.cpp`, `presets_window.h`, tests: Save/Rename/Delete moved into each preset row as native icon actions (user rows all enabled; Default row rename/delete disabled and save only when active). Added `save_named`/`rename_named`/`delete_named` host callbacks so row actions target that preset. Removed Close button and bottom action bar; History/Back is a header button top-right (Back only in inline history view). User preset rows use star icon, default rows document icon. List shows 9 rows.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - inline presets history view

- `presets_window.cpp`, `presets_logic.h`: removed the separate history window. `History` switches the Presets window to an inline full-width history view (same header/cards, grouped by preset) with a `Back` button; selecting an edit loads it and returns to the two-column preset view. User presets use edit icon, defaults use star icon, history entries use clock icon.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - presets window restyle

- `presets_window.cpp`, `presets_logic.h/.cpp`, `presets_window.h`, `eq_gui.cpp`, tests: Presets window now uses the same header/content card layout and list rows as the main pages (flat rows, separators, hover/selected states, native Fluent icons via `PresetsHost::icon_font`). Actions are icon+text buttons; `Save as...` removed because `Save` already opens the name prompt (same preset or new). Save uses accent, Rename/Delete/History neutral. History window restyled to match. Delete/overwrite keep their confirmation prompts.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - accent-derived meters, mixer volume consistency and chrome

- `eq_gui.cpp` `load_theme()`: meter palette (`Theme::green/yellow/red`) is now the semantic green/amber/red blended 20% with the current Windows accent, so meters/peak meters follow the theme while keeping green -> amber -> red meaning.
- Mixer (`mixer_window.cpp`, `mixer_logic.h`): per-app volume shows 0..100% like the Windows volume mixer; fader travel maps 1:1 to the Windows volume scalar (25% position = 25%); wheel steps 5 percentage points; Save uses accent, Ignore neutral, Mute/Solo/limiter toggles accent, native Fluent chevron on the preset button. Test updated for scalar mapping.
- Rules updated in `AGENTS.md` and `skills\lightapo-engineering\SKILL.md` for accent-derived meter colors.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0. Not committed/released.

## 2026-12-23 - system-accent buttons, native chevrons, anchored popups, presets columns/history window

- UI (`src/gui/eq_gui.cpp`, `src/gui/recordings_window.cpp`): positive/active buttons now use `g_theme.accent`/`on_accent` (Save, Record, Play, CLIP guard, Bypass/global on-off, Active tag); discard/negative uses neutral controls (Ignore/discard). Native chevrons via `g_icon_font` (Segoe Fluent Icons, fallback Segoe MDL2 Assets; U+E70D/U+E70E), replacing hand-drawn GDI chevrons. All in-window popup menus share `show_anchored_popup_menu()` anchored under their control, clamped/flipped inside monitor work area.
- Presets (`src/gui/presets_window.cpp/.h`, `presets_logic.*`, tests): two columns (Your presets left, Default presets right) with independent scrollbars; History moved to a `History...` button that opens a separate `LightAPO - Preset history` window listing snapshots from all preset history folders; clicking a snapshot loads it as unsaved. Window widened to 728 logical px with 8 px gutters.
- Rules: added strict colors/theme, typography/icons and popup-placement rules to `AGENTS.md` and `skills\lightapo-engineering\SKILL.md`.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0; `release-local.ps1` installed locally with matching hash (v1.2.29). Not committed/released.

## 2026-12-23 - v1.2.29 release

- Release `v1.2.29` from `main`: recorder with per-application capture (WASAPI process loopback, `Stereo mix` / `Microphone` / `Stereo mix + Microphone` base plus optional `Application audio` selector; app replaces stereo mix, combined with a microphone source gives app + mic), global `Ctrl+Alt+R` start/stop hotkey, and automatic clipboard copy + Windows notification when a recording stops (GUI, tray or hotkey). Details in the entry below.
- Verified locally: `release-local.ps1` build + `test_engine` exit 0, `test_com` exit 0; installed hash matches build; app v1.2.29 left open. Release assets built by the Release workflow on tag push.

## 2026-12-23 - per-app recording, global recording hotkey, auto copy on stop (local build)

- Recorder model: base sources `Stereo mix` / `Microphone` / `Stereo mix + Microphone` plus an independent optional **Application audio** selector (`Recorder > Source` submenu with `None` + apps from the audio sessions on the default output). A selected application replaces the stereo mix: with base Stereo mix it captures the app alone; with a microphone source it captures app + microphone. Target is stored as executable path (registry `RecorderAppExe`/`RecorderAppName`) and resolved to a live PID at start (`recorder_list_apps()`, `recorder_set_app_target()`, `recorder_app_exe/name()` in `src/gui/audio_recorder.*`).
- Per-app capture uses WASAPI process loopback (`ActivateAudioInterfaceAsync`, `AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK`, include process tree; Windows 11 / build 20348+; links `mmdevapi.lib` in `scripts\build.bat`). The completion handler must answer `IAgileObject` or activation fails with `E_ILLEGAL_METHOD_CALL (0x8000000E)`; the operation object must stay alive until the callback. Format is hardcoded to `WAVEFORMATEXTENSIBLE` 48 kHz 32-bit float stereo (`KSDATAFORMAT_SUBTYPE_IEEE_FLOAT`, `KSAUDIO_SPEAKER_STEREO`) with `AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK` because `GetMixFormat` returns `E_NOTIMPL` on the virtual device (OBS-tested path).
- Global hotkey `Ctrl+Alt+R` (`RegisterHotKey` in `WM_CREATE`, `WM_HOTKEY` toggles recording like the tray command, `UnregisterHotKey` on destroy; logs if the combo is taken). Source menu shows the hotkey hint; start from hotkey shows a tray notification.
- Every user stop (GUI Stop button, tray, hotkey) calls `finish_recording_ui(hwnd, true, true)`: copies the MP3 to the clipboard (paste with Ctrl+V) and shows the Windows tray notification.
- Verified: BUILD_OK, `test_engine` and `test_com` exit 0 (labels updated: `Stereo mix`, `Stereo mix + Microphone`, `Auto-level mic + stereo mix`); `release-local.ps1` installed locally (hash matches, v1.2.28). End-to-end smoke: a looping `SoundPlayer` in a PowerShell process was captured by process loopback (49 KB MP3 for 3 s), file appeared in the clipboard; global path (stereo mix) captured 33 KB; both recorded from hotkey toggle. Test files removed and registry left on `Stereo mix` with no app target. Not committed, not released.

## 2026-12-22 - v1.2.28 release

- Release `v1.2.28` from `main`: merges PRs #52 (clean uninstall/restore audio without backup, ordered app exit, quiet uninstall), #53 (settings list hover above area), #54 (minimize to taskbar, slow timers while hidden), #55 (finish recordings/save on shutdown, config save retry, 256 KB config cap), #56 (connector use via HD Audio default device), #57 (linear-in-block full-scale guard, pending engine waits during crossfade).
- Verified locally: `release-local.ps1` build + `test_engine` exit 0, `test_com` exit 0; installed LightAPO.exe hash matches build, DisplayVersion 1.2.28 in uninstall key; app v1.2.28 left open. Release assets built by the Release workflow on tag push.
- Standby: PR #50 (normalizer + mixer, draft; crackle part superseded by #57), PR #51 (side panels, stacked on #50), PR #58 (redesign draft).

## 2026-12-22 - use of the connectors without PinConfigOverrideVerbs

- Branch `fix/connector-use`. `src/gui/rtk_audio.cpp`: the number that the driver gives for each jack is the "default device" of the High Definition Audio standard, not the role that the app uses. The rear line output (0) appeared as "Line in" and the digital output (4) as "Speakers".
- Verified by reading the raw values of an ALC1220 board: 0 for the rear output, 10 for both microphones, 2 for the front headphones, 4 for the digital output. Not verified: the value after changing the use of a connector.

## 2026-12-22 - v1.2.27, safer setup

- `src/setup/setup.cpp` and `scripts/build.bat`: setup loads DLLs only from System32, never from the folder it runs in (usually Downloads). It removes links without following them.
- `scripts/install.ps1`: the legacy `%ProgramData%\LightEQ` folder is migrated only when Administrators or SYSTEM own it; links are skipped and only `.txt` and `.json` files are copied.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` 205 PASS, `test_com` 7 PASS and the new `src/tests/test_installer.ps1` 6 PASS (it also runs in CI). With test DLLs next to it, the code of the 1.2.26 setup loads one of them and this one loads none; the same with administrator rights in an update on a real PC, with a local build that has these setup changes.
- Not verified yet: uninstall and a clean PC.

## 2026-12-22 - LightSuite organization migration

- Repository moved from `LeSoviet/LightAPO` to `LightSuite/LightAPO`; local origin updated.
- Updated release/license badges and download links (`README.md`), update-check API and release URL validation (`src/common/update_check.cpp`, `src/gui/eq_gui.cpp`) and test expectations (`src/tests/test_engine.cpp`) from `LeSoviet` to `LightSuite`.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; locally installed build hash matches `build\LightAPO.exe` and the app was reopened.

## 2026-12-22 - v1.2.26 release

- Fixes presets window sections: bundled profile names always appear under "Default presets" and only non-bundled profiles under "Your presets" (`src/gui/presets_window.cpp`).
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; packaged `dist\LightAPO-v1.2.26-win64.zip` and `LightAPO-Setup.exe`; installed locally with matching hash.

## 2026-12-22 - presets sections by bundled name

- Presets window classified bundled profiles by content comparison against embedded RCDATA; older installed profile copies without the new limiter fields were flagged as user presets (13 items in "Your presets"). Changed `src/gui/presets_window.cpp` so bundled names are always in "Default presets" and only non-bundled profiles are in "Your presets".
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; local install hash matches build; presets window screenshot shows YOUR PRESETS (4) and DEFAULT PRESETS (9).

## 2026-12-22 - v1.2.25 mixer button placement

- Main header restored to preset selector + Cancel/Save + More + Bypass; Mixer button moved into the Peak meter card at the left of the L/R bars, vertically centered. Removed the "Peak meter" label; GR readout moved under the Mixer button when the limiter is on; meter bars restored to their original x/width.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; packaged `dist\LightAPO-v1.2.25-win64.zip` and `LightAPO-Setup.exe`.

## 2026-12-22 - delivery rule clarified

- Updated the workspace `AGENTS.md`, LightAPO `AGENTS.md` and `skills\lightapo-engineering\SKILL.md` to require delivering the updated installed LightAPO build running and visible for the user after every edit/fix/feature (not only releases); build/test artifacts or `build\LightAPO.exe` alone are not a deliverable. Same delivery rule clarified for LightAPM and LightMonitor docs.
- Docs/rule files only; no code changes.

## 2026-12-22 - v1.2.24 release

- Release `v1.2.24` packages the installer security checks (`install.ps1`, setup error path, diagnostics log path), complete-profile presets with explicit limiter defaults, main header Mixer button, themed horizontal-bar mixer with shared preset controls and crisp alpha icons, and the DirectWrite ellipsis lifetime fix.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; `release-local.ps1 -NoInstall` packaged `dist\LightAPO-v1.2.24-win64.zip` and `LightAPO-Setup.exe` with matching SHA-256 files.

## 2026-12-22 - local polish: security, presets, mixer, icons

- Installer (`scripts/install.ps1`, `src/setup/setup.cpp`, `src/gui/diagnostics.cpp`): refuse reparse-point/junction or non-Administrators/SYSTEM-owned `%ProgramData%\LightAPO`; reject reparse points for fixed data paths; move `install.log` to `%SystemRoot%\Logs\LightAPO-install.log`; diagnostics reads it with legacy fallback. Verified script parser + helper behavior (user-owned dir refused, installed admin-owned dir accepted, junction refused); full UAC install smoke pending.
- Presets (`resources/profiles/*.txt`, `resources/default_config.txt`, `README.md`): preset remains a complete profile including limiter/normalizer; all bundled profiles now carry explicit limiter defaults. Limiter edits use existing Save/Ignore flow.
- GUI/mixer (`src/gui/eq_gui.cpp`, `src/gui/mixer_window.cpp`, `src/gui/mixer_window.h`, `src/gui/ui_text.cpp`): Mixer button in main header; mixer UI reworked to the main window's horizontal-bar style (960x824, card header, Applications rows with Volume/Pan bars, Output card with L/R meters, Limiter card); mixer header mirrors the main preset controls (preset selector opens Presets, Cancel/Save when unsaved, Close) sharing the active profile state; app icons use shell image-list + alpha-preserving DIB extraction; System sounds uses SIID_DESKTOPPC; ellipsis trimming sign lifetime fixed in DirectWrite helper.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` and `test_com` exit 0; light mixer screenshot inspected; theme changes propagate through `mixer_set_theme`.

## 2026-12-22 - pending work checklist

- Added `docs/todo.md` with actionable LightAPO checklist: PR #48 silence-gap fix, installer reparse-point/log hardening, preset = complete profile (EQ + limiter/normalizer) persistence and built-in defaults, mixer button in main window + themed mixer UI rework.
- Merged PR #49 on `main` (`832a039`); fixed PR #48 with a silence-gap reset in `FlatFallback`, added continuous-audio tests, and merged it as `ab56058` (included `bc58655`).
- Verified on the merged PR branch before merge: `scripts\build.bat` BUILD_OK, `test_engine` and `test_com` exit 0.
- Next: preset/profile persistence decision, mixer button + themed mixer UI, installer security follow-up with Jokz.

## 2026-12-22 - README presentation polish

- `README.md`, `docs/screenshots/icon.png`: centered icon/title/badge header with release, Windows, C++17, Win32, APO/WASAPI and Media Foundation badges, quick links, centered demo/screenshots and consistent Author section. Content/compatibility matrix preserved.
- Docs only; no code or build changes. Verified all referenced image files exist.

## 2026-12-22 - v1.2.23 compatibility hardening release

- Recorder (`src/gui/audio_recorder.cpp`): Media Foundation init failures now report the failed stage and HRESULT and mention installing the Media Feature Pack on Windows N/KN; MP3 flow unchanged.
- APO (`src/apo/LightAPO.cpp`, `src/tests/test_com.cpp`): documented and asserted that `APOInitSystemEffects`/`2`/`3` share the endpoint-properties prefix; `Initialize` accepts SE2/SE3 sized data while keeping the Windows 10 legacy path. `test_com` covers SE2 and SE3 initialization.
- GUI (`src/gui/eq_gui.cpp`): unavailable Realtek states clear stale control state, ignore hidden control hit tests, avoid writing Realtek settings, and show a driver hint on the Microphone page.
- Docs (`README.md`): added compatibility/support matrix covering Windows 10 22H2/11 x64, N/KN Media Feature Pack, shared-mode-only APO/loopback, DRM, new endpoints, Realtek driver requirement, admin rights and the Windows 11 CAPX/`IAudioSystemEffects3` limitation.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0 (including SE2/SE3 init). Tagged `v1.2.23` and published via Release workflow.

## 2026-12-22 - v1.2.21 release

- Release `v1.2.21` via the `Release` CI workflow. Docs/rules follow-up: interaction-direction guidance in `AGENTS.md`/skills and this memory; binaries retain the v1.2.20 feature set with the version stamp updated.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` and `test_com` exit 0, local install hash matches build.

## 2026-12-22 - interaction direction rule

- Added the interaction-direction rule (wheel up = increase value / scroll toward top; drag up/right = increase; scrollbar thumb moves with offset) to `AGENTS.md` and `skills\lightapo-engineering\SKILL.md`.
- Audited LightAPO slider/knob drags, wheel handlers and list scrollbars (main EQ, mixer, presets/history, recordings): directions are consistent; LightMonitor native trackbar wheel was inverted and fixed in the LightMonitor repo.

## 2026-12-22 - v1.2.20 release

- Release `v1.2.20` via the `Release` CI workflow. Includes README cleanup, UI spacing/text hierarchy rules, presets window scrollbars plus user/default sections (edited default detection), tray left-click status notification with `NIF_REALTIME` throttle, and installer auto-launch of LightAPO after install.
- Verified locally: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0, `release-local.ps1` install hash matches build, presets window checked visually.

## 2026-12-22 - UI spacing and text hierarchy rules

- Added mandatory UI spacing (4/8/12/16 px scale, >= 8 px gutters, centered scrollbars) and text hierarchy rules to `AGENTS.md` and `skills\lightapo-engineering\SKILL.md`; mirrored the rule in LightMonitor's `AGENTS.md` and skill.
- Presets window hierarchy: added small semibold font (`g_small_bold_font`), exposed `small_bold_font`/`title_font` to `PresetsHost`; title 26 semibold, subtitle small secondary, column headers 14 semibold primary, section headers small semibold uppercase secondary, body standard, status feedback small semibold accent.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` and `test_com` exit 0, installed local build, visually checked presets window screenshot.

## 2026-12-22 - installer auto-launch, tray notification throttle, presets sections

- `src/setup/setup.cpp`: after a successful install, launches `LightAPO.exe` through the shell user token (`CreateProcessWithTokenW`, `explorer.exe` fallback) before the success dialog. Setup message flow otherwise unchanged.
- `src/gui/tray.cpp` and LightMonitor `src/lightmonitor.c`: tray status notifications use `NIF_INFO | NIF_REALTIME` so repeated left clicks discard instead of queueing stale toasts.
- Presets window (`presets_logic.*`, `presets_window.cpp`, `resources/LightAPO.rc`): added visible draggable scrollbars for profiles/history; profiles grouped into "Your presets" (created or edited by user) above "Default presets". Bundled profile RCDATA is embedded in the GUI exe to detect edited defaults by content comparison; user-first order also applies to tray preset list.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0 (new scrollbar/section checks), `test_com` exit 0, local install matches build, presets window visually checked (sections, scrollbar spacing, scrolling).

## 2026-12-22 - tray left-click status notification

- Single left click on the tray icon now shows a Windows notification with `EQ: On/Off` and `Preset: <active preset>` instead of opening the tray menu; right click still opens the menu and double click restores the window.
- Added `tray_status_summary()` in `src/gui/tray_logic.h`, wired it in `src/gui/eq_gui.cpp` (`TIMER_TRAY_CLICK`) and covered it with two `test_engine` checks.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0.

## 2026-12-22 - README cleanup

- Rewrote `README.md` into concise sections (EQ/output, mixer, recorder, Realtek, desktop integration, download/install, requirements, screenshots, build) and tightened build/release instructions.
- Docs only; no code or build changes. Verified all referenced screenshots and license file exist.

## 2026-12-22 - v1.2.19 issue 16 refactor merged

- Merged PRs #44 (presets/history), #45 (diagnostics report), #46 (tray icon/menu), #47 (recordings window), rebasing each onto main to resolve shared-file conflicts (`eq_gui.cpp`, `scripts/build.bat`, `src/tests/test_engine.cpp`).
- `src/gui/eq_gui.cpp` reduced from 6921 to 5196 lines; modules live in `presets_window.*`/`presets_logic.*`, `diagnostics.*`/`diagnostics_logic.*`, `tray.*`/`tray_logic.h`, `recordings_window.*`/`recordings_window_logic.h`.
- Rebase integration: recordings `open_recordings_window` and `copy_file_to_clipboard` now use the recordings module from tray/recorder paths (`tray_open_recordings`, `recordings_host()`); tray host callback signature unchanged.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` 183 PASS / 0 FAIL (presets, diagnostics, tray, recordings checks all in one binary), `test_com` PASS, GUI smoke (main + More render correctly). Closed issue #16 with v1.2.19 release.

## 2026-12-22 - #16 refactor PRs (pending review)

- Four independent PRs from `main` (`cef1502`), each moving one module out of `src/gui/eq_gui.cpp` with no behavior changes and Win32-free logic covered by `test_engine` (all built with `scripts\build.bat`, `test_engine` + `test_com` green):
  - #44 `refactor/presets-history`: presets/history helpers + presets window (`presets_window.*`, `presets_logic.*`), eq_gui 6921 -> 6259, 91 PASS.
  - #45 `refactor/diagnostics-report`: diagnostics report (`diagnostics.*`, `diagnostics_logic.*`), eq_gui -> 6655, 102 PASS.
  - #46 `refactor/tray-icon-menu`: tray icons/menu (`tray.*`, `tray_logic.h`), eq_gui -> 6691, 109 PASS.
  - #47 `refactor/recordings-window`: recent recordings window (`recordings_window.*`, `recordings_window_logic.h`), eq_gui -> 6341, 118 PASS.
- Branches are parallel from main, so they conflict on shared files (`eq_gui.cpp`, `scripts/build.bat`, `src/tests/test_engine.cpp`); merge order will need rebasing.
- Worktrees under `..\lightapo-wt\{presets,diagnostics,tray,recordings}` kept for review follow-ups. Do not merge until owner review.

## 2026-12-22 - v1.2.18 window layout polish

- Fixed window size for all pages (`kClientH = 824`); removed the per-page resizing experiment (user disliked the window jumping).
- More page: header title aligned with Back; Diagnostics card same internal padding as Updates (24 px, h=88, 40 px button); Updates/Diagnostics gaps even with ~16 px bottom margin.
- Main page fills the window: peak meter card moved down (y=508, bars 532/552, scale 568, CLIP block+hit+text all consistent), recorder card y=600 h=208 with content shifted down (+12 px) and recorder meter scale below the L/R rows (no overlap with the "R" label).
- Local-only iteration first, then released as v1.2.18.

## 2026-12-22 - v1.2.17 per-endpoint flat ring and optional signing

- Release `v1.2.17` (CI workflow). PR #42 (fixes #4): APO reads `PKEY_AudioEndpoint_GUID` from `pAPOEndpointProperties` and uses `flat-<endpoint GUID>.bin` (`lighteq_flat_path_for_endpoint`), legacy `flat.bin` fallback; removed persistent `write_lock`/`ref_count` (magic `LEF3`); recorder opens default endpoint ring then legacy and falls back to WASAPI loopback if the tap sequence stalls >1.5 s; install/uninstall clear legacy and per-endpoint rings.
- PR #43 (refs #11): optional Authenticode signing in `Release` workflow via repo secrets `WINDOWS_PFX_BASE64` / `WINDOWS_PFX_PASSWORD`; signs exe/dll, rebuilds setup with `scripts\build.bat setup`, signs setup; skipped when secrets absent. Certificate still needed to actually sign.
- Remaining open: #16 (more `eq_gui.cpp` modules), #4 live hardware verification of multi-endpoint capture.
- #11 closed as not planned: no paid Authenticode certificate; CI build + GitHub provenance attestations + SHA-256 are in place and the workflow keeps optional signing steps ready for `WINDOWS_PFX_BASE64` / `WINDOWS_PFX_PASSWORD` secrets if a certificate or free OSS signing service becomes available.

## 2026-12-22 - v1.2.16 preset helpers module

- Release `v1.2.16` (CI workflow). PR #41 (refs #16): extracted `trim_copy`, `valid_preset_name`, `history_date_key`, `history_label` from `eq_gui.cpp` into `src/common/preset_utils.{h,cpp}` with 9 new `test_engine` checks; `build.bat` compiles the module in GUI and test_engine targets.
- Remaining open: #16 (more modules from `eq_gui.cpp`), #11 (Authenticode certificate), #4 (pagefile-backed per-endpoint shared ring replacing `flat.bin`).

## 2026-12-22 - v1.2.15 limiter smoothing, mixer and install wait

- Release `v1.2.15` (published by Release CI workflow). Merged contributor PRs #38, #39, #40:
  - #38: limiter moved to `src/apo/limiter.{h,cpp}` with moving-minimum release + box-filter smoothing, new limiter tests in `test_engine`; default release kept automatic (0 ms) as follow-up on main; `build.bat` test_com also excludes `atls.lib`.
  - #39 / #30: per-app **Mixer** window in `src/gui/mixer_window.*`, `mixer_sessions.*`, `mixer_logic.h`, `ui_theme.h` (volume, pan, mute, solo with saved `MixerSoloMuted` recovery, meters, master volume + limiter controls incl. `limiter_lookahead_ms`). Opened from tray `Mixer...`. Follow-up on main removed the header Mixer button so the preset selector keeps its 244 px width (no ellipsis); Auto clip stays paused while limiter is on.
  - #40: `install.ps1` waits for `LightAPO`/`LightEQ` processes to exit and retries DLL/EXE copy for ~5 s.
- Remaining open issues: #16 (split remaining `eq_gui.cpp` modules), #11 (Authenticode signing pending certificate), #4 (pagefile-backed per-endpoint shared ring replacing `flat.bin`).

## 2026-12-22 - v1.2.14 soft output limiter

- Release `v1.2.14` (version bump commit `af6164b`, PR #37). Published by the `Release` GitHub Actions workflow (build + tests + SHA-256 + build provenance attestation). Installed locally and verified.
- #29 soft limiter: `src/apo/apo_engine.cpp/.h` implements a stereo-linked 3 ms lookahead limiter (instant attack, hold, exponential release, no RT allocations) after EQ/preamp/low-shelf, also active when EQ is bypassed. `src/common/config_format.*` adds `limiter_enabled` (default off), `limiter_ceiling_db` (-12..0, default -1), `limiter_release_ms` (0 = auto 80 ms). `src/common/meter_shared.h` publishes gain reduction dB. GUI exposes Tray > Output limiter (Enabled, Ceiling, Release) and `GR x.x dB` in the Peak meter. Diagnostics reports limiter settings.
- Tests: `test_engine` covers parser clamp, ceiling enforcement, linked stereo gain, 271-sample total latency at 48 kHz and quiet passthrough; `test_com` covers APO + flat capture checks.
- Earlier same day: #35 single-precision runtime FFT (`v1.2.13`), #36 extracted update check helpers to `src/common/update_check.*` with tests (first step of #16), #27 replaced #31 for flat-tap heartbeat/cleanup, #34 UTF-8 preset/recording paths, #33 CI release workflow, #32 hard safety limiter, #28 flat-curve fast path. `v1.2.12` and `v1.2.13` also built by CI.
- Open issues: #30 per-app mixer proposal, #16 split remaining `eq_gui.cpp` modules, #11 Authenticode signing (needs certificate), #4 pagefile-backed per-endpoint shared ring replacing `flat.bin`. #3 closed as fixed by #27.
- Contributor j0KZ has been greenlit on #29/#30/#4; check for duplicate/open PRs before starting work on those issues.
