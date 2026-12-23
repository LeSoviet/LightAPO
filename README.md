<p align="center">
  <img src="docs/screenshots/icon.png" width="96" height="96" alt="LightAPO icon">
</p>
<h1 align="center">LightAPO</h1>
<p align="center">
  <strong>Native Windows audio toolkit in one lightweight Win32 app.</strong><br>
  Equalizer with three modes, presets, per-app mixer, output limiter, loudness meter and flat MP3 recorder.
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
  <a href="#features">Features</a> ·
  <a href="#download">Download</a> ·
  <a href="#installation">Installation</a> ·
  <a href="#compatibility-and-limitations">Compatibility</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#building">Building</a>
</p>

An equalizer for everything your PC plays, with a mixer, a limiter, a loudness meter and a recorder in the same window.

<p align="center">
  <img src="docs/screenshots/advanced.png" alt="LightAPO with the Advanced equalizer, the recorder and the Master meter" width="900">
</p>

## Features

### Equalizer
- **Simple**: 4, 6 or 8 points that you drag on a curve.
- **Advanced**: up to 24 bands with six shapes (bell, shelves, cuts and notch) and the sound behind the curve.
- **Original**: the 31-band graphic equalizer.
- Bass control shared by the three modes, preamp and Auto clip, which lowers the preamp when the sound clips.
- Built-in presets and your own, with their earlier versions.

### Master and mixer
- Peak, RMS and loudness (LUFS) meter, and the Windows volume.
- Folding mixer with volume, balance, mute and solo for each app.
- Output limiter (off by default): ceiling, 1.5/3/6 ms lookahead and automatic or manual release.

### Recorder
- Records the PC audio, a microphone or both, as MP3 in `Music\LightAPO Recordings`.
- The PC audio is recorded as it was before the equalizer.
- Auto level or your own levels, pause and resume, and a list of recordings to play or copy.

### Microphone and connectors
- With any driver: volume, mute and level of each microphone, and boost, automatic gain and format when the device has them.
- The connectors of the PC with their place, color and use, as Windows reports them.
- With a Realtek driver: change the use of a connector, front panel options, noise suppression and echo cancellation.

### Windows integration
- Seven themes: Dark and Light (with a choice of colors), Studio Gray, Studio Black, Retro 98, Blue 2001 and Paper.
- Works with the keyboard and with screen readers, and follows the scale of each screen.
- Tray icon with a menu for the equalizer, presets, recorder and mixer.
- Checks for updates at most once a day, and never downloads them by itself.
- Settings, Help prepares a report of a problem, ready to paste in a GitHub issue. You see all of it before you copy it.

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
| Uninstall | Settings > Apps, or `.\scripts\uninstall.ps1`. It asks whether to keep presets and settings (`-RemoveData` deletes them) |

## Compatibility and limitations

| Area | Support |
| --- | --- |
| Operating system | Windows 10 22H2 and Windows 11, x64 only (ARM64 is not supported) |
| Windows N/KN | Install the Media Feature Pack for Media Foundation MP3 recording |
| Audio path | Shared-mode only; exclusive-mode and ASIO streams bypass the APO (Microsoft-documented behavior) |
| Recorder | WASAPI loopback is shared-mode only and cannot capture DRM-protected content |
| New audio endpoints | Headsets, USB, Bluetooth or HDMI/DisplayPort outputs connected after installation need Setup re-run (or manual repair) to attach the APO |
| Realtek only | Changing the use of a connector, the front panel options, noise suppression and echo cancellation. The rest works with any driver |
| Permissions | Administrator rights are required for install, uninstall and the MPO toggle (reboot required); the app itself runs without elevation |

Windows 11 APO note: LightAPO is a legacy `IAudioSystemEffects` APO. It handles `APOInitSystemEffects`, `APOInitSystemEffects2` and sized `APOInitSystemEffects3` initialization data, but does not implement the Windows 11 CAPX `IAudioSystemEffects3` interface or its Settings, Notifications, Logging and Threading frameworks. On Windows 11 it relies on the legacy APO compatibility path.

## Screenshots

| Simple | Original |
| --- | --- |
| <img src="docs/screenshots/simple.png" alt="Simple mode, with six points on a curve"> | <img src="docs/screenshots/original.png" alt="Original mode, with 31 faders"> |
| **Mixer and limiter** | **Connectors** |
| <img src="docs/screenshots/mixer.png" alt="Mixer open under the equalizer"> | <img src="docs/screenshots/connectors.png" alt="Connectors page in Settings"> |

<p align="center">
  <img src="docs/screenshots/themes.png" alt="The seven themes: Dark, Light, Studio Gray, Studio Black, Retro 98, Blue 2001 and Paper">
</p>

The apps, connectors and sound of these pictures are examples.

## Building

Visual Studio with **Desktop development with C++** (x64). The version is defined in `src\common\app_version.h`.

- `.\scripts\build.bat` builds `LightAPO.dll`, `LightAPO.exe`, `LightAPO-Setup.exe` and the test binaries.
- `.\scripts\release-local.ps1 -BackupDir <dir>` builds, runs tests, packages the release zip, writes SHA-256 files and installs the build locally (add `-NoInstall` to skip the install).
- Pushing a `v*` tag runs the `Release` workflow: build, tests, packaging, build provenance attestation and GitHub release. Optional Authenticode signing uses the `WINDOWS_PFX_BASE64` and `WINDOWS_PFX_PASSWORD` repository secrets.

## License

MIT. See [LICENSE](LICENSE).

## Author

Daniel Khadour
