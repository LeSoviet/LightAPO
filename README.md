# LightAPO

Native Windows audio toolkit for sound control: 31-band graphic EQ, presets, per-app mixer, output limiter, flat MP3 recorder and Realtek controls in one lightweight Win32 app.

## Demo

![LightAPO demo](docs/screenshots/demo.gif)

## Features

### EQ and output
- 31-band graphic EQ with preamp and low-shelf bass control.
- Live peak meter, power-icon bypass and automatic clip guard.
- Built-in and custom presets with snapshot history.

### Mixer
- Per-app volume, pan, mute and solo on the default output.
- Master soft limiter (off by default): ceiling, 1.5/3/6 ms lookahead and automatic or manual release.

### Recorder
- Sources: microphone, stereo mix or both.
- Flat stereo capture taken before the EQ, with pause/resume and MP3 output to `Music\LightAPO Recordings`.
- Auto-level or manual microphone/stereo levels, L/R meter and a recent recordings window with play/stop and copy to clipboard.

### Realtek
- Microphone volume, mute, boost, noise suppression, echo cancellation and format.
- Front-panel popup, jack retasking and recording-device mode. Requires a compatible Realtek driver.

### Desktop integration
- Light and dark Windows 11-style UI, per-monitor DPI aware.
- Tray icon and menu for EQ, presets, recorder, limiter, mixer, settings and updates; left-clicking the tray icon shows EQ state and the active preset in a notification.
- Settings: start with Windows, start minimized, always on top, remember window position and MPO toggle.
- More page: update check (GitHub Releases, at most once per day) and diagnostics report.

## Download

Download `LightAPO-Setup.exe` from [Releases](https://github.com/LeSoviet/LightAPO/releases/latest) and run it. UAC is required; LightAPO opens automatically after installation.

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

![LightAPO main window and presets window](docs/screenshots/collage-main.png)

![LightAPO settings, microphone and connectors pages](docs/screenshots/collage-pages.png)

## Building

Visual Studio with **Desktop development with C++** (x64). The version is defined in `src\common\app_version.h`.

- `.\scripts\build.bat` builds `LightAPO.dll`, `LightAPO.exe`, `LightAPO-Setup.exe` and the test binaries.
- `.\scripts\release-local.ps1 -BackupDir <dir>` builds, runs tests, packages the release zip, writes SHA-256 files and installs the build locally (add `-NoInstall` to skip the install).
- Pushing a `v*` tag runs the `Release` workflow: build, tests, packaging, build provenance attestation and GitHub release. Optional Authenticode signing uses the `WINDOWS_PFX_BASE64` and `WINDOWS_PFX_PASSWORD` repository secrets.

## License

MIT. See [LICENSE](LICENSE).

## Author

Daniel Khadour
