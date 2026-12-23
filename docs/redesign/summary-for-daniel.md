# LightAPO redesign: summary for Daniel

**We would like your opinion.** It is built and it works, in the branches `redesign/01-themes` to `redesign/15-resize` of a fork, but every part is open to change and nothing has been merged.

## The idea

LightAPO stays an equalizer. It only borrows the look and the habits of music production software: one window, the curve in the center, a vertical master meter, and a mixer that folds away. It also has to stay as light as it is today (0 % CPU and 6.7 MB of memory with the window hidden), so it stays in Win32 and GDI+.

![Main window in Advanced mode](../screenshots/advanced.png)

## What would change

- **Mixer and limiter** become a panel in the main window instead of a separate window.
- **Three equalizer modes:** Simple (4, 6 or 8 points), Advanced (up to 24 bands with six shapes) and Original (your 31 bands, unchanged). Your DSP engine already handles the new curves, so it does not need changes. Existing presets open in Original.
- **Meter:** vertical, with peak, RMS and loudness (LUFS). This is the only part that changes the APO.
- **Recorder:** clearer buttons. The recording source moves to Settings.
- **More becomes Settings**, with seven sections and tooltips.
- **Microphone and connectors** work with any driver, and show Realtek options only on Realtek hardware.
- **Diagnostics:** Copy produces a ready-to-paste GitHub issue. Send report opens a draft in the user's mail program; the app holds no credentials.
- **Seven themes**, made of colors only: Dark, Light, Studio Gray, Studio Black, Retro 98, Blue 2001 and Paper. The two classic ones are inspired by their time and copy no logos or artwork.

More pictures of the app: [mixer](../screenshots/mixer.png), [Simple](../screenshots/simple.png), [Original](../screenshots/original.png), [themes](../screenshots/themes.png). First sketches: [equalizer modes](sketches/2-equalizer-modes.png), [Settings](sketches/3-settings.png), [microphone and connectors](sketches/4-microphone-connectors.png), [themes](sketches/5-themes.png), [dark tones](sketches/6-dark-tones.png). Values and devices in the sketches are examples.

## Fixes that are ready to review

While preparing this we found problems in version 1.2.26 that do not depend on the redesign. Each one is a small local branch with tests:

1. Installer hardening. We will explain the details in private.
2. A clean uninstall that keeps presets unless the user asks to delete them.
3. The wrong row lighting up in the settings list.
4. Minimize hiding the window instead of sending it to the taskbar.
5. Recordings and unsaved changes lost when Windows shuts down.
6. The use of the connectors shown wrong with some Realtek drivers.
7. Crackle when the preamp or the bands push the sound over the maximum.
8. Keyboard and screen reader support for the main window, plus automated UI tests.

They pass the engine tests, the audio component tests and the UI tests on one PC and in the CI of the fork. The redesign with these fixes is installed on that PC. A real uninstall has not been tested yet.

## Your pull requests 50 and 51

We saw them when this was already built. They change the same window, so both designs cannot be merged as they are:

- Pull request 51 puts Mixer, Presets and Recordings inside the window with side panels. Here the mixer opens at the side, and Presets and Recordings are pages.
- The normalizer of pull request 50 is not in the redesign. It can be added later as a card of the Master column.
- Our fix for the crackle changes the same lines as yours. Only one of them should be merged.

## Code signing

Windows warns about LightAPO because it is not signed. We suggest [SignPath Foundation](https://signpath.org/terms), which is free for open source, and only you can apply.

- They may say no: they ask for a verifiable reputation, and the project is new.
- SignPath Foundation would appear as the publisher.
- Every release would need a manual approval, and everyone on the team needs two-factor authentication.
- We already prepared the version information and the README text in a local branch. The README still needs the names of the authors, reviewers and approvers.

## What we need from you

1. Do you agree with the direction, and is there anything you would not change?
2. Which of the two window designs do you prefer to continue with?
3. Are the theme names fine?
4. Do you want to apply to SignPath?

The full plan, with stages and risks, is in [plan.md](plan.md) (in Spanish).
