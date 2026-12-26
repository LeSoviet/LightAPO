<p align="center">
  <img src="docs/screenshots/icon.png" width="96" height="96" alt="LightAPO icon">
</p>
<h1 align="center">LightAPO</h1>
<p align="center"><strong>Native Windows audio toolkit in one lightweight Win32 app.</strong></p>
<p align="center">
  <a href="https://github.com/LightSuite/LightAPO/releases/latest"><img src="https://img.shields.io/github/v/release/LightSuite/LightAPO?style=for-the-badge&logo=github&label=release&color=2ea44f" alt="Latest release"></a>
  <a href="#compatibility"><img src="https://img.shields.io/badge/Windows-10%2022H2%20%7C%2011%20x64-0078D4?style=for-the-badge&logo=windows&logoColor=white" alt="Windows 10 22H2 and Windows 11 x64"></a>
  <a href="#building"><img src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white" alt="C++17"></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/LightSuite/LightAPO?style=for-the-badge&color=blue" alt="MIT License"></a>
</p>

## What it is

One native app for the whole audio chain: 31-band EQ, presets with snapshots, per-app mixer, output limiter, auto clip guard, MP3/MP4 recorder and Realtek controls. It installs as a system APO on the render endpoints you choose.

## Why

Equalizer APO + Peace + a vendor console + a separate recorder is four tools for one job. LightAPO replaces the stack with a single tiny native program.

## Inspiration

Equalizer APO + Peace, rebuilt as one self-contained app.

## Features

- **EQ & presets:** 31-band graphic EQ, preamp, low-shelf bass, bypass, live meter; presets store EQ scope, mixer and limiter as configured, with snapshots.
- **Clip guard & limiter:** automatic preamp turn-down on clipping (your manual preamp is preserved); soft limiter with ceiling, lookahead and release.
- **Mixer:** per-app volume/pan/mute/solo on the default output (solo restores everything on exit, even after a crash), master volume.
- **Recorder:** mic / stereo mix (pre-EQ flat tap) / both, optional app-audio source and Apply-EQ capture; MP3 or MP4 out, copied to the clipboard on stop with a notification. Hotkey `Ctrl+Alt+R`.
- **Realtek:** mic level/mute/boost, noise suppression, echo cancellation, format, front-panel popup and jack retasking where the driver supports it.
- **Tray quick panel:** EQ, presets, tone sliders, auto clip and record/pause from one click.

## Download

Run `LightAPO-Setup.exe` from [Releases](https://github.com/LightSuite/LightAPO/releases/latest). Setup detects your playback devices, then lets you pick **All playback devices** or **Selected output device** as injection target (persisted). Data lives in `%ProgramData%\LightAPO` (legacy `LightEQ` data migrates). Uninstall from Settings > Apps.

## Usage

Left-click the tray icon for the quick panel, double-click for the full window. Save/Discard icons appear only while something differs from the saved preset. New endpoints (USB/Bluetooth/HDMI) added after install need a Setup re-run with **All playback devices** to attach the APO.

## Screenshots

<p align="center">
  <img src="docs/screenshots/main-window.png" alt="LightAPO main window" width="900">
  <img src="docs/screenshots/collage-main.png" alt="LightAPO main window and presets" width="900">
</p>
<p align="center">
  <img src="docs/screenshots/collage-pages.png" alt="LightAPO settings, microphone and connectors" width="950">
  <img src="docs/screenshots/quick-panel.png" alt="LightAPO tray quick panel" width="300">
</p>

## Compatibility

Windows 10 22H2 / Windows 11 x64. Shared-mode only: exclusive-mode and ASIO streams bypass the APO (Windows behavior). Windows N/KN needs the Media Feature Pack for MP3/MP4 recording. Realtek pages need a compatible Realtek driver.

## Building

Requires Visual Studio with **Desktop development with C++** (x64).

```powershell
.\scripts\build.bat              # full build: DLL, GUI, setup, test binaries
.\scripts\build.bat skip-tests   # iteration: DLL + GUI only, fast
.\scripts\release-local.ps1 -BackupDir <dir>   # build + test_engine + test_com + package + local install
```

## Author

Daniel Khadour — MIT, see [LICENSE](LICENSE).
