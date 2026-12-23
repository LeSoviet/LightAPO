# LightAPO redesign: summary for Daniel

**We would like your opinion before writing any redesign code.** Nothing here has been pushed, and every part is open to change.

## The idea

LightAPO stays an equalizer. It only borrows the look and the habits of music production software: one window, the curve in the center, a vertical master meter, and a mixer that folds away. It also has to stay as light as it is today (0 % CPU and 6.7 MB of memory with the window hidden), so it stays in Win32 and GDI+.

![Main window with the mixer closed and open](sketches/1-main-window.png)

## What would change

- **Mixer and limiter** become a panel in the main window instead of a separate window.
- **Three equalizer modes:** Simple (4, 6 or 8 points), Advanced (up to 24 bands with six shapes) and Original (your 31 bands, unchanged). Your DSP engine already handles the new curves, so it does not need changes. Existing presets open in Original.
- **Meter:** vertical, with peak, RMS and loudness (LUFS). This is the only part that changes the APO.
- **Recorder:** clearer buttons. The recording source moves to Settings.
- **More becomes Settings**, with seven sections and tooltips.
- **Microphone and connectors** work with any driver, and show Realtek options only on Realtek hardware.
- **Diagnostics:** Copy produces a ready-to-paste GitHub issue. Send report opens a draft in the user's mail program; the app holds no credentials.
- **Seven themes**, made of colors only: Dark, Light, Studio Gray, Studio Black, Retro 98, Blue 2001 and Paper. The two classic ones are inspired by their time and copy no logos or artwork.

More pictures: [equalizer modes](sketches/2-equalizer-modes.png), [Settings](sketches/3-settings.png), [microphone and connectors](sketches/4-microphone-connectors.png), [themes](sketches/5-themes.png), [dark tones](sketches/6-dark-tones.png). Values and devices in the pictures are examples.

## Fixes that are ready to review

While preparing this we found problems in version 1.2.26 that do not depend on the redesign. Each one is a small local branch with tests:

1. Installer hardening. We will explain the details in private.
2. A clean uninstall that keeps presets unless the user asks to delete them.
3. The wrong row lighting up in the settings list.
4. Minimize hiding the window instead of sending it to the taskbar.
5. Recordings and unsaved changes lost when Windows shuts down.
6. Keyboard and screen reader support for the main window, plus automated UI tests.

They pass 224 engine tests and 35 UI tests on one PC. A real install and uninstall with these changes, and the new CI steps, have not been tested yet.

## Code signing

Windows warns about LightAPO because it is not signed. We suggest [SignPath Foundation](https://signpath.org/terms), which is free for open source, and only you can apply.

- They may say no: they ask for a verifiable reputation, and the project is new.
- SignPath Foundation would appear as the publisher.
- Every release would need a manual approval, and everyone on the team needs two-factor authentication.
- We already prepared the version information and the README text in a local branch. The README still needs the names of the authors, reviewers and approvers.

## What we need from you

1. Do you agree with the direction, and is there anything you would not change?
2. Can we open the six fixes as separate pull requests?
3. Are the theme names fine?
4. Do you want to apply to SignPath?

The full plan, with stages and risks, is in [plan.md](plan.md) (in Spanish).
