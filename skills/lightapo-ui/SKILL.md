---
name: lightapo-ui
description: Mandatory LightAPO UI/style rules and the UI-only build, visual verification and delivery workflow. Read before any change to windows, layout, fonts, colors, icons, buttons, lists, popups, prompts or chrome.
---

# LightAPO UI and Style Rules

## Workflow (mandatory)

1. **UI/style-only changes** (layout, fonts, colors, icons, spacing, wording, chrome, hover/focus states, window polish): do **not** run the setup installer, APO driver reinstall, COM/endpoint registration or `release-local.ps1`. Do:
   - `cmd /c scripts\build.bat` -> `BUILD_OK`.
   - `build\test_engine.exe` and `build\test_com.exe` -> exit 0. If a test binary was not built, build first or report plainly that it was not run; never skip silently.
   - Phase 2 only (parent session; Portable agent rules in `AGENTS.md` govern): stop the previous `LightAPO` GUI process and launch `build\LightAPO.exe`; leave it open for the user to inspect. It uses the already installed APO/DLL runtime. Subagents stop after build/tests and static capture review; visual interaction happens only in phase 2 or by the user live (there is no same-session GUI sandbox: the single-instance mutex forwards to the live instance).
   - Optionally replace only `%ProgramFiles%\LightAPO\LightAPO.exe` if already elevated; never reinstall the driver for UI-only work.
2. **Real logic/runtime changes** (APO/DSP, COM registration, endpoints, installer/uninstaller/setup payload, paths/config affecting audio runtime, service behavior): full local install with `scripts\release-local.ps1 -BackupDir <dir>` (accept UAC), verify installed `LightAPO.exe`/`LightAPO.dll` hashes match `build\`, leave installed app open. Releases or explicit user requests always use the full workflow.
3. **Always inspect with your eyes:** capture real windows with `PrintWindow` (not only the main window) and review main, More, Microphone, Connectors, Presets, inline history, Mixer and Recordings when relevant. Navigate with `SendMessage` clicks on client coordinates only on an instance you launched yourself in phase 2 or in a sandbox (never synthetic input on the user's live instance), wait for repaint, capture each window, inspect spacing, alignment, fonts, icons, colors and text hierarchy. Do not claim visual verification without a capture.
4. If UAC is blocked, install fails or a check was skipped, say so plainly with actual output and which build/version is running.

## Typography (single source of truth)

- Shared fonts only (no ad-hoc fonts, no GDI text when `draw_text`/DirectWrite applies):
  - `g_font`: body/labels 14 px normal.
  - `g_small_font`: hints/metadata/descriptions 11 px normal.
  - `g_small_bold_font`: status feedback and section/eyebrow headers 11 px semibold.
  - `g_title_font`: column/card titles 14 px semibold.
  - `g_header_font`: page titles 26 px semibold.
  - `g_button_font` (main/presets/recordings/prompts) and `button_font` (mixer): **13 px semibold** for every button label; fields/selectors keep body font.
  - `g_icon_font`: 12 px Segoe Fluent Icons with Segoe MDL2 Assets fallback.
- Mixer fonts use `client_px` (DPI only), **never** `kLayoutScale`; scaling the layout must not shrink text. Mixer body font is 14 px like main.
- Text hierarchy: title (largest semibold primary) > subtitle (small secondary) > column/section headers (semibold secondary, uppercase eyebrow for lists) > body/values (body primary) > hints/meta (small secondary) > feedback/status (small semibold accent). Never flat.
- Prompt/button labels are centered in their rects; Back/Snapshots header buttons are text-only plain buttons, never custom icon buttons.

## Colors and theme

- Never hardcode action/button colors. Positive/confirm/active controls (Save/OK, Play, Record, Bypass/global on-off, auto-clip, selected toggles, active state labels) use `g_theme.accent` with `g_theme.on_accent` (or mixer `ink_on` equivalent).
- Cancel/discard/negative controls (Ignore/discard, Pause, Stop) use neutral `control`/`control_hover`/`control_pressed`/`control_border`/`text`.
- Row `Delete` text button: neutral at rest; hover/pressed fills with `accent` and `on_accent`; disabled on Default uses neutral + `text2`.
- Green/red remain only for meters, clipping/recording indicators and non-button marks. Meter palette `Theme::green`/`yellow`/`red` is derived in `load_theme()` by tinting semantic green/amber/red with the current Windows accent; keep green -> amber -> red meaning.
- Light/dark and accent changes go through `Theme`/`g_theme` (`load_theme`, `mixer_set_theme`); no per-window palettes.

## Icons and chrome

- Native Windows glyphs via `g_icon_font` drawn with DirectWrite (`draw_text`): chevrons down U+E70D / up U+E70E, star U+E734 on every preset row (yours and defaults) and every snapshot row. No hand-drawn pixelated 1 px GDI chevrons/arrows.
- Back/Snapshots/Close/Source/Recordings and all plain buttons share `draw_plain_button` look: rounded 4 px, neutral fill/border, text-only centered. Never draw custom icon buttons for header navigation.
- Presets header carries only its nav button (`Snapshots`, or `Back` in the snapshots view) at 592..696, y=23..53 — no `Close` button in Presets/Snapshots (native title bar closes it); Recordings keeps its header `Close`. Button labels are drawn with plain `DT_VCENTER` in `ui_text_draw` (no vertical nudge: an earlier +10% nudge made button texts sit slightly low everywhere and was reverted).
- Settings toggle `EmbeddedWindows` (default off): Presets/Recordings/Mixer/Recorder setup open as child windows inside the main window instead of top-level windows; while one is embedded the main page paints only its background and ignores mouse input, and the meter timer repaints when it closes. Embedded Presets additionally shows `Close` next to `Snapshots`/`Back` (no title bar to close it with); top-level Presets never shows it.
- Custom windows use the same pattern: `theme.bg` background, header card (`16,6..70`, radius 8, `card` + `card_border`), title at `32,8` (26 semibold), subtitle `32,42` (11 secondary), content card below (`y=78`, radius 8). Header action button at `592..696`/`464..528`, `y=18..48`.
- Presets window: `728x568`; two cards side by side (`340` wide, 16 left / 372 right), 9 visible rows, flat list rows with separators/hover/accent current bar, independent scrollbars centered in their gutters (>= 8 px). Header buttons Back/Snapshots text-only plain button.
- Presets rows: star icon + label + only a `Delete` text button on user presets (disabled/neutral on Default); no Save/Rename row actions. Selecting a preset or snapshot closes Presets and returns to main, where Save/Discard live.
- Snapshots is an inline view inside the same Presets window (never a third window): full-width content card, group headers as tinted strips with an accent bar, entries with star icon, title count = snapshot entries only; `Back` top-right returns to preset view; Esc behaves like Back. Mixer header follows the same pattern as other windows: title on top, subtitle directly below it on the left.
- Recordings window: `560x572`; header card + content card; flat rows with separators, per-row `Copy` then `Play/Stop`, scrollbar with the standardized 12 px gutter from the rows inside the card; footer shows status (small semibold accent) or count hint.
- Main: header profile selector, Save/Discard icon buttons, Settings, Bypass power; Recorder order is `Record · timer · Pause`; right column `Recordings` above `Setup` (Recorder setup window, not the app Settings page); `REC`/`PAUSED` centered above the timer; Save/Discard unsaved state on main.
- Mixer is a sub-window: author on 960x824 canvas and scale uniformly with `kLayoutScale` (880/960 = 0.9167) to fit the 880x756 client exactly, **centered** via `layout_off_x/y` in `px`/`py`/`logical_x`/`logical_y` and the GDI+ transform in `setup` (matters when the work-area clamp shrinks the scale); never anchor it top-left or every control drifts left with an empty strip at right. Page headers (Settings/Microphone/Connectors) use the same geometry as Presets/Recordings: card 6..70, title 8..42, subtitle 42..58, header button 23..53. Header card is 72 logical tall (screen size ≈ other windows after scaling) with title/subtitle air like Presets; app rows are 66 tall on a 76 pitch, 5 visible. Fonts use DPI scale only (never layout scale). Limiter rows share explicit vertical centers: Ceiling +64, Lookahead +104, Release +146, Gain reduction +188 (labels, buttons, sliders and values aligned horizontally). Per-app volume shows 0..100% matching Windows scalar; fader maps 1:1 to scalar; wheel 5 percentage points.
- Settings page cards use consistent hierarchy: small secondary card label, body/status, small hint, right-aligned action buttons. `Preset contents` uses a 3-way segmented switch (selected segment accent + on_accent); `Updates & diagnostics` is one card with `Check now`/`Update now` and `Copy report` on the same row.
- Recorder setup window copies Settings row styling: 50 px rows in one card (x28..win-28, label x44 +7 body, desc +27 small secondary, separators x44..win-40), switches at win-80, triple segmented switch for Source (`Stereo mix | Microphone | Stereo mix + Microphone`) in a Preset-contents-style block, selector for Application audio, MP3/MP4 segmented control on the Output format row; same layout width-stretched when embedded.

## Spacing, popups and prompts

- Spacing scale 4/8/12/16 logical px; card padding 12-16; >= 8 px between controls/buttons; scrollable lists (Presets columns, Snapshots, Recordings, Mixer app list) use vertical scrollbars and keep a standardized **12 px** between content and scrollbar (Mixer rows end at 912, bar at 924..932) — this ruled gutter applies only to list scrollbars, never to volume/EQ sliders; never crowd card edges.
- Interaction direction: wheel up increases value / scrolls up; down decreases / scrolls down; drag up/right increases; scrollbars move down/right with offset. Never invert.
- Popup menus: shared `show_anchored_popup_menu()` using `px()` + `ClientToScreen()`, anchored under trigger with 8 px gap, flip above if needed, clamp to monitor work area; never cursor/unrelated positions.
- Prompt dialogs (`420x150`): inner content `x=26,w=368`, message centered horizontally and vertically, button group centered (`121..205` / `215..299`; single alert OK `168..252`), edit aligned to `26..394`. Confirm before destructive overwrite/delete.
- Status/hint text at bottom of Presets/Recordings: small regular secondary for hints, small semibold accent for feedback; adapt hint to view.
- Before finishing: capture and inspect all affected windows; verify grid alignment, gutters, typography hierarchy, icon rendering, hover states and no clipped/overlapping controls.
