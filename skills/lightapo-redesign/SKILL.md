---
name: lightapo-redesign
description: Rules for building the approved LightAPO redesign - layout, equalizer modes, meter, mixer panel, Settings, devices, themes, weight limits and UI checks. Use when changing anything the user sees in the redesign, or when adding a theme, an equalizer mode, a Settings page or a tooltip.
---

# LightAPO Redesign

Read `AGENTS.md` and `skills\lightapo-engineering\SKILL.md` first. This guide only adds what the redesign changes. The approved design is in `docs\redesign\`: `sketches\` for the look, `palettes.md` for the colors, `plan.md` for the stages.

## Before You Start

- The redesign is programmed in the branches `redesign/01-themes` to `redesign/12-settings`. Each one is on top of the one before it: review and merge them in that order. A fix goes in the branch where the problem started, and then up through the others.
- The app stays an equalizer. No tracks, timeline or projects.

## Layout

- One window. The equalizer has the most space; recorder and mixer go below it, the Master column goes on the right.
- Top bar order: preset, Save, Revert, mode selector, Settings, On.
- Opening the mixer shrinks the curve. Nothing else moves or changes size.
- Preamp and Auto clip stay at the bottom of the Master column.
- Auto clip is dimmed while the limiter is on, with the tooltip "Limiter is already on". The app already ignores Auto clip in that case.
- Settings goes from general to particular: General, Appearance, Equalizer, Recording, Microphone, Connectors, Help. It opens in General.
- Labels are short and in English. Secondary information goes in a tooltip, not on the page. A control must be understandable without its tooltip.

## Equalizer Modes

- `Original` keeps its 31 bands and its behavior. Existing presets open in `Original`, unchanged.
- `Simple` has 4, 6 or 8 points, chosen in Settings. `Advanced` goes from 0 to 24 bands.
- Shapes in `Advanced`: Bell, Low shelf, High shelf, Low cut, High cut, Notch.
- The Bass point is the existing low shelf (`lowshelf_fc`, `lowshelf_gain_db`), shared by the three modes. Every other band belongs to its own mode, so changing the mode never deletes work.
- The GUI turns the bands into 512 `graphic_eq` points. Do not add filters to the APO for this.
- Keep the curve math free of Windows calls, in its own file, covered by `test_engine`.
- Gestures: drag moves frequency and gain, wheel up narrows the band, double-click adds a band in `Advanced`. Arrow keys do the same as dragging.

## Meter

- Peak, RMS and loudness are calculated in the APO, after the limiter. The GUI only draws them.
- When `LightEqMeterShared` changes, change its magic number so old files are recreated. An old DLL with a new GUI, and the opposite, must show an empty meter and never wrong numbers.
- Nothing in the audio callback may allocate memory, lock or write files.

## Devices

- Ask each device what it offers and show only that. Never keep a list of brands.
- Three groups: works with any driver, depends on the device, Realtek only.
- Do not show "Plugged in" when the device cannot detect it.
- Realtek code stays in `rtk_audio.*`; generic Core Audio code goes in its own file.

## Themes

- The Appearance page shows each theme as the main window in small, with one line that says what it looks like. Say next to each color what it changes.
- A theme is a table of colors plus a corner radius, a font and flat or raised surfaces. No images.
- Take the values from `docs\redesign\palettes.md`. Never write a color in drawing code.
- Contrast: 4.5:1 for text, 3:1 for marks, borders and curves.
- The classic themes are inspired by their time. Never copy logos, names, bitmaps or skins.
- Violet is the fixed default. Using the Windows accent color is an option.

## Diagnostics

- The user sees the exact text before it is copied or sent, and only that text leaves the app.
- `Send report` opens a draft in the user's mail program. The app never sends mail and never holds credentials.
- `Send report` stays hidden until the project defines an address.

## Weight Limits

Measure before and after each stage, on the same PC:

| State | Limit |
|---|---|
| Window hidden | 0.00 % CPU |
| Window visible, no sound | 0.1 % CPU |
| Window visible, sound playing | 0.7 % CPU |
| Private memory added by the whole redesign | 1 MB |

- Meters, spectrum and animations stop when they cannot be seen.
- No web engine, no new runtime and no new library without the user's approval.

## Checks for Each Stage

1. `scripts\build.bat`, `build\test_engine.exe`, and `build\test_com.exe` if the APO changed.
2. Every new control goes on its page with `Ui::put()`, and the UI tests in `src\tests\ui` cover its click, hover and keyboard use.
3. Look at the pictures that the UI tests leave in `build\ui-shots` at 125 %, 150 % and 200 %. `--tour` adds every page in every theme.
4. Weight measured against the table above: `dotnet run --project src\tests\ui -c Release -- . --weight`.
5. The old `Original` presets still produce the same curve.
6. Update `AGENTS.md` in the same pull request when a stage replaces one of its rules, such as the header order.
