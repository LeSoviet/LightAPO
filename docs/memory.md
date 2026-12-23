# LightAPO - Floating Memory

Short internal handoff between models, chats and sessions. Newest entry first. Add date, commit/tag, files touched, summary, verification and open follow-ups. No secrets or machine-specific data.

## 2026-12-22 - right panel text via ui_text_draw, maximize blocked, active toggle buttons

- Right panel (`src/gui/right_panel.cpp`) `text()` now uses `ui_text_draw` (DirectWrite) like the main window and side panel, with the GDI fallback; that was why Collapse/Action buttons and other right panel text rendered in a different font. Include `ui_text.h` added.
- Maximize disabled again (`WS_MAXIMIZEBOX` removed from the main window style, kept the fit/center relayout logic).
- Popup menus (preset selector, mic format, connector roles, recorder Source) now anchor to `g_content_origin` so they open under their buttons when panels shift the content; committed as `cab7e08` on the PR branch.
- Side panel output dB text now matches the main meter: same smoothing (attack 0.5 / release 0.965) and numeric text refreshed every 4th tick from `num_l/num_r/num_red` copies (bars stay fast); `7cbb84a`.
- Left panel blink on open fixed: the child window is created without `WS_VISIBLE` and shown (`side_panel_show()`) after `relayout_side_panel` positions it, so it never paints at the provisional size/scale; `fe1231a`.
- Header preset button and the Recorder card Recordings button show the active (accent + on_accent) state while the right panel preset/recordings view is open, matching Mixer/DSP toggles; new `draw_side_toggle_button` helper in `eq_gui.cpp`.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; installed locally (hashes match) and `LightAPO.exe` left open. Not released, not committed.

## 2026-12-22 - auto-fit layout: window scale fits panels, panels stretch when maximized

- `relayout_side_panel` (`src/gui/eq_gui.cpp`) now picks a scale that fits `kClientW + side + right` in the monitor work area (shrinks g_scale, recreates GDI objects and panel scales) and centers the window on the work area; opening one or both panels never pushes the right panel off screen, and closing panels grows the scale back. When maximized it only shrinks if the layout would not fit.
- Panels stretch to the available height instead of leaving holes: `side_panel.*` mixer layout values (`kAppsH/kVisible/kOutputY/kLimiterY/kMasterSliderY/kCeilSliderY/kReleaseSliderY/kDspCardH/kDspBarY/kDspRow`) are runtime values recomputed by `layout_side_height()` from the client height (Applications shows more rows; Output/Limiter shift down; DSP card grows); `right_panel.*` equivalents recomputed by `layout_right_height()` (extra split between Profiles and History lists, Actions pinned below, Recordings list shows more rows, scroll positions re-clamped). Wired via `side_panel_set_bounds`/`right_panel_set_bounds`/`*_set_scale`.
- Style alignment: side panel body/section fonts 13 -> 14 to match main and right panels; right panel buttons now use the 11 semibold small-button font and its section headers got the accent tick + right-aligned hint pattern (Profiles/History/Actions/Recent recordings).
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; installed locally (hashes match) and `LightAPO.exe` left open. Not released, not committed. Follow-ups: verify on the user's monitor (both panels fit, maximized has no holes), screenshots pending.

## 2026-12-22 - render fixes: clipped main paint, panel double buffer, maximize + centered content

- Main window `WM_PAINT` (`src/gui/eq_gui.cpp`) now paints the content block clipped to the dirty rect (translated by the content origin) for both closed and open panel states; the meter tick (33 ms) repaints only its card instead of the full 960x824 block. `WM_ERASEBKGND` fills `g_theme.bg` so maximized margins look right.
- Side panel (`src/gui/side_panel.cpp`) live overlay is now composited offscreen (cached static background + live overlay into a memory bitmap, single blit) instead of drawing directly to the screen DC; removes the flicker in the Mixer output section.
- Window is now maximizable (`WS_MAXIMIZEBOX`): `WM_SIZE` + new `layout_panels()` anchor the left panel at the left edge, the right panel at the right edge and center the main content block horizontally and vertically (`g_content_origin`); input mapping uses `content_x/content_y`. `relayout_side_panel` skips resizing while maximized. Layout unchanged when not maximized.
- Render debug HUD (`src/gui/ui_debug.*`) kept; while the HUD is open it appends per-second stats (`fps/avg/max/dirty/total` per window) to `%PROGRAMDATA%\ui_debug.log`, and paints over 25 ms are logged there too. Link error of the earlier attempt fixed (log_stats definition placement).
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; `release-local.ps1` installed locally with matching hashes; `LightAPO.exe` v1.2.26 relaunched and left open. Not released, not committed.

## 2026-12-22 - Render debug overlay (local build for testing)

- New `src/gui/ui_debug.*`: runtime paint-debug HUD for the custom-painted windows. `Ctrl+Shift+D` toggles a topmost HUD (fps, avg/max paint ms, dirty-rect size, paint total and a 64-sample duration graph per tracked window: `main`, `side`, `right`); `Ctrl+Shift+F` toggles a dirty-rect flash mode that alternately fills each repaint region with a tag-colored overlay so flickering regions become visible; paints over 25 ms are throttled-logged to `<PROGRAMDATA>\ui_debug.log`. Wired in `eq_gui.cpp` (WM_PAINT both paths, WM_KEYDOWN, WM_DESTROY shutdown), `side_panel.cpp` and `right_panel.cpp` (WM_PAINT + WM_KEYDOWN); added to `scripts\build.bat`.
- Suspected flicker/perf cause found while wiring (not yet fixed): main window WM_PAINT with a side panel open repaints the whole content bitmap (`paint_all`) unclipped on every meter tick (33 ms), and panel live-overlay painting draws directly to screen DC; verify with the HUD/flash and then clip or cache.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0, `test_com` exit 0; `release-local.ps1` installed locally with matching hash; `LightAPO.exe` v1.2.26 relaunched and left open. Not released, not committed.

## 2026-12-22 - Normalizer module (local build for testing)


- Added a ReplayGain-style loudness normalizer module separate from the mixer, inserted before the limiter in `EqEngine` (`src/apo/apo_engine.*`); `EqEngine::latency_samples()` includes the normalizer safety limiter. Current implementation in `src/apo/normalizer.*` is the ReplayGain 1.0 on-the-fly analyser with the equal-loudness Yule/Butterworth filter tables (`src/apo/rg_filters.h`, coefficients by David Robinson/Glen Sawyer, LGPL 2.1+): 50 ms analysis blocks in a rolling 30 s histogram (600 blocks), 95th-percentile loudness (ReplayGain 64.82 reference), 1.5 s of silence restarts the measurement without resetting the current gain (APO has no track-change notification), gain toward ReplayGain + target offset with the response smoothing and shared stereo gain, boost/cut clamps, silence gate, internal 1.5 ms lookahead safety limiter at -0.1 dBFS. Gain is also capped by the loudest peak of the 30 s window so it never pushes peaks above -1 dBFS (unless max cut prevents it), rises at most 2 dB/s and falls at most 12 dB/s. `Normalizer::carry_over()` + `EqEngine::adopt_state()` preserve the normalizer state when `APOProcess()` swaps in a new engine after a config save (peaks are re-measured because EQ/preamp may have changed). Do not call `reset()` per track; the DSP handles silence gaps itself.
- Config/profile fields `normalizer_enabled`, `normalizer_target_db` (offset around -18 LUFS, default 0, range -12..+12), `normalizer_max_boost_db` (+10 dB default), `normalizer_max_cut_db` (25 dB default), `normalizer_response_ms` (1000 default, range 250..4000); defaults off, clamped/parsed/saved in `src/common/config_format.*`. Presets include normalizer settings; legacy files use defaults.
- Mixer: added the `Logarithmic volume` On/Off toggle in the Output card (`src/gui/mixer_window.*`, `src/gui/mixer_logic.h`, `src/gui/eq_gui.cpp`, registry `LogarithmicVolume`); when on, per-app and Windows master faders map travel linearly in dB from -60 dB to 0 dB (default off keeps the squared curve).
- Mixer volume fix: per-app and Windows master faders still buffer the target, but `step_volumes()` (20 ms timer) now applies dirty targets on every tick via `apply_volumes()` instead of waiting 120 ms idle, then keeps targets briefly and flushes on mouse up/close (`finish_volumes()`). The Windows volume fader mirrors the native Windows endpoint scalar 1:1 (0-100%, same handle position, `Get/SetMasterVolumeLevelScalar`); the Logarithmic app volume toggle applies only to per-app faders (`src/gui/mixer_sessions.*`, `src/gui/mixer_window.cpp`, `src/gui/mixer_logic.h`).
- Preamp crackle fix (`src/apo/LightAPO.cpp`): new engine warms up at least 100 ms (`warmup_left_ = max(latency_samples(), sample_rate_ * 0.1)`), final APO safety limiter is now per-sample with instant attack / 50 ms release (`safety_gain_`, reset in `LockForProcess`), and a config arriving during a crossfade is put back with `pending_.compare_exchange_strong` instead of being dropped.
- Auto clip guard is skipped while the normalizer (or limiter) is enabled, so it no longer lowers the preamp in a loop with normalization; normalizer output stays just below full scale so it does not trip clip detection or the APO block safety limiter.
- Shared meter reports `normalizer_gain_bits` (magic bumped to `LEQN`); `LightAPO.cpp` publishes current gain.
- New `src/gui/normalizer_window.*` themed module window (On/Off, live gain bar, Target level (-12..+12 dB offset), Max boost, Max cut, Response sliders, shared profile/Save/Ignore/Close header); opened from the Normalizer button under Mixer in the main meter card (`src/gui/eq_gui.cpp`) and from the tray menu (`tray.*`, `tray_logic.h`); diagnostics report normalizer settings; `resources/default_config.txt` includes defaults.
- In-window left side panel (`src/gui/side_panel.*`): Mixer and DSP (Normalizer renamed to DSP in UI/tray/diagnostics/README) now open in a single window instead of separate windows. Clicking Mixer/DSP toggles or switches the panel; the main window expands by the sidebar width and shifts its content right; Collapse/Escape closes it. The panel caches its background and repaints only live meters/gain to avoid flicker; layout is compact (4 app rows, output/limiter, DSP sliders).
- In-window right side panel (`src/gui/right_panel.*`): Presets and Recordings open in a compact right sidebar; the header preset button, Recordings button and tray entries open/toggle it, Collapse/Escape closes it. Presets stacks profiles, history and Save/Save as/Rename/Delete actions vertically; Recordings shows 10 compact rows with Copy and Play/Stop (clipboard/MCI). Left and right panels can coexist and the main window width accounts for both.
- Verified: `scripts\build.bat` BUILD_OK, `test_engine` exit 0 (config round-trip/clamp + pre-drop/drop equal loudness measured after the 1 s response converges, target offset shift, boost/cut clamps, gate, stereo image, transient clamp, limiter-after-normalizer, mixer linear/log fader curve checks), `test_com` exit 0; `release-local.ps1 -BackupDir <temp>` installed locally with matching exe/dll hashes; GUI screenshots inspected; installed app left open. Not released, not committed.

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
