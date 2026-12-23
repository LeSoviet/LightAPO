<p align="center">
  <img src="docs/screenshots/icon.png" width="96" height="96" alt="LightAPO icon">
</p>
<h1 align="center">LightAPO</h1>
<p align="center">
  <strong>Native Windows audio toolkit in one lightweight Win32 app.</strong><br>
  31-band graphic EQ, presets, per-app mixer, output limiter, flat MP3 recorder and Realtek controls.
</p>
<p align="center">
  <a href="https://github.com/LightSuite/LightAPO/releases/latest"><img src="https://img.shields.io/github/v/release/LightSuite/LightAPO?style=for-the-badge&logo=github&label=release&color=2ea44f" alt="Latest release"></a>
  <a href="#compatibility-and-limitations"><img src="https://img.shields.io/badge/Windows-10%2022H2%20%7C%2011%20x64-0078D4?style=for-the-badge&logo=windows&logoColor=white" alt="Windows 10 22H2 and Windows 11 x64"></a>
  <a href="#building"><img src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white" alt="C++17"></a>
  <a href="#features"><img src="https://img.shields.io/badge/Framework-Win32-24292F?style=for-the-badge&logo=windows&logoColor=white" alt="Win32"></a>
  <a href="#features"><img src="https://img.shields.io/badge/Audio-APO%20%2F%20WASAPI-7C3AED?style=for-the-badge" alt="Audio APO and WASAPI"></a>
  <a href="#features"><img src="https://img.shields.io/badge/Recorder-Media%20Foundation-2563EB?style=for-the-badge" alt="Media Foundation recorder"></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/LightSuite/LightAPO?style=for-the-badge&color=blue" alt="MIT License"></a>
</p>
<p align="center">
  <a href="#demo">Demo</a> ·
  <a href="#features">Features</a> ·
  <a href="#download">Download</a> ·
  <a href="#installation">Installation</a> ·
  <a href="#compatibility-and-limitations">Compatibility</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#building">Building</a>
</p>

Native Windows audio toolkit for sound control: 31-band graphic EQ, presets, per-app mixer, output limiter, flat MP3 recorder and Realtek controls in one lightweight Win32 app.

## Demo

<p align="center">
  <img src="docs/screenshots/demo.gif" alt="LightAPO demo" width="640">
</p>

## Features

### EQ and output
- 31-band graphic EQ with preamp and low-shelf bass control.
- Live peak meter, power-icon bypass and automatic clip guard.
- Built-in and custom full-profile presets (EQ, preamp, bass shelf and limiter/normalizer settings) with snapshot history.

### Mixer
- Per-app volume, pan, mute and solo on the default output.
- Master soft limiter (off by default): ceiling, 1.5/3/6 ms lookahead and automatic or manual release.

### DSP
- Loudness leveling module separate from the mixer, opened from the DSP button under Mixer (or the tray menu) as the left-side panel of the main window.
- ReplayGain 1.0 on-the-fly loudness normalization over a rolling 30 s window (restarts after 1.5 s of silence), with a peak-based gain ceiling: target offset (-12..+12 dB, 0 dB default), max boost (+10 dB), max cut (25 dB) and response (1 s default), with a live gain readout; off by default.
- Mixer: per-app and Windows volume faders with an optional logarithmic curve (-60 dB to 0 dB) alongside the default squared fader curve.

### Recorder
- Sources: microphone, stereo mix or both.
- Flat stereo capture taken before the EQ, with pause/resume and MP3 output to `Music\LightAPO Recordings`.
- Auto-level or manual microphone/stereo levels, L/R meter and a recent recordings window with play/stop and copy to clipboard.

### Realtek
- Microphone volume, mute, boost, noise suppression, echo cancellation and format.
- Front-panel popup, jack retasking and recording-device mode. Requires a compatible Realtek driver.

### Desktop integration
- Light and dark Windows 11-style UI, per-monitor DPI aware.
- Tray icon and menu for EQ, presets, recorder, limiter, mixer, normalizer, settings and updates; left-clicking the tray icon shows EQ state and the active preset in a notification.
- Settings: start with Windows, start minimized, always on top, remember window position and MPO toggle.
- More page: update check (GitHub Releases, at most once per day) and diagnostics report.

## Download

Download `LightAPO-Setup.exe` from [Releases](https://github.com/LightSuite/LightAPO/releases/latest) and run it. UAC is required; LightAPO opens automatically after installation.

- Installs to `%ProgramFiles%\LightAPO` with a desktop shortcut and an **Installed apps** entry.
- Data is stored in `%ProgramData%\LightAPO`; legacy `%ProgramData%\LightEQ` is migrated automatically.
- The manual package `LightAPO-v*-win64.zip` contains the setup, binaries, scripts, resources, screenshots and source.

## Installation

| Action | How |
| --- | --- |
| Install or upgrade | Run `LightAPO-Setup.exe` |
| Manual install (elevated) | `.\scripts\install.ps1` |
| Uninstall | Settings > Apps, or `.\scripts\uninstall.ps1` |

## Compatibility and limitations

| Area | Support |
| --- | --- |
| Operating system | Windows 10 22H2 and Windows 11, x64 only (ARM64 is not supported) |
| Windows N/KN | Install the Media Feature Pack for Media Foundation MP3 recording |
| Audio path | Shared-mode only; exclusive-mode and ASIO streams bypass the APO (Microsoft-documented behavior) |
| Recorder | WASAPI loopback is shared-mode only and cannot capture DRM-protected content |
| New audio endpoints | Headsets, USB, Bluetooth or HDMI/DisplayPort outputs connected after installation need Setup re-run (or manual repair) to attach the APO |
| Realtek pages | Microphone and Connectors require a compatible Realtek driver and are unavailable on other audio hardware |
| Permissions | Administrator rights are required for install, uninstall and the MPO toggle (reboot required); the app itself runs without elevation |

Windows 11 APO note: LightAPO is a legacy `IAudioSystemEffects` APO. It handles `APOInitSystemEffects`, `APOInitSystemEffects2` and sized `APOInitSystemEffects3` initialization data, but does not implement the Windows 11 CAPX `IAudioSystemEffects3` interface or its Settings, Notifications, Logging and Threading frameworks. On Windows 11 it relies on the legacy APO compatibility path.

## Screenshots

<p align="center">
  <img src="docs/screenshots/collage-main.png" alt="LightAPO main window and presets window" width="900">
</p>
<p align="center">
  <img src="docs/screenshots/collage-pages.png" alt="LightAPO settings, microphone and connectors pages" width="950">
</p>

## Building

Visual Studio with **Desktop development with C++** (x64). The version is defined in `src\common\app_version.h`.

- `.\scripts\build.bat` builds `LightAPO.dll`, `LightAPO.exe`, `LightAPO-Setup.exe` and the test binaries.
- `.\scripts\release-local.ps1 -BackupDir <dir>` builds, runs tests, packages the release zip, writes SHA-256 files and installs the build locally (add `-NoInstall` to skip the install).
- Pushing a `v*` tag runs the `Release` workflow: build, tests, packaging, build provenance attestation and GitHub release. Optional Authenticode signing uses the `WINDOWS_PFX_BASE64` and `WINDOWS_PFX_PASSWORD` repository secrets.

## License

MIT. See [LICENSE](LICENSE).

## Author

Daniel Khadour
