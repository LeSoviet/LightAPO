# LightAPO

A lightweight native Windows audio toolkit that replaces **Equalizer APO + Peace + Realtek Audio Console + Free PC Audio Recorder** in one app: 31-band EQ, presets, Realtek controls and a flat MP3 recorder with tray integration.

## Demo

![LightAPO demo](docs/screenshots/demo.gif)

## Download

Download `LightAPO-Setup.exe` from [Releases](https://github.com/LeSoviet/LightAPO/releases/latest), run it and accept the UAC prompt. It installs to `%ProgramFiles%\LightAPO`, creates a desktop shortcut and adds an **Installed apps** entry. Data is stored in `%ProgramData%\LightAPO` (legacy `%ProgramData%\LightEQ` is migrated automatically).

Manual package: `LightAPO-v*-win64.zip` (setup, binaries, scripts, resources, screenshots, source).

## Features

- **EQ**: 31-band graphic EQ, preamp, bass gain/frequency, live peak meter, history.
- **Presets**: dedicated window to apply, save, save as, rename, delete and restore snapshots; standard and tuned presets.
- **Bypass & Clip**: power-icon bypass for instant A/B; auto-clip guard that lowers preamp while clipping.
- **Mixer**: per-app volume, pan, mute and solo (Ctrl+click for several apps), plus a soft output limiter with adjustable ceiling, lookahead and release (off by default).
- **Recorder**: Microphone / Stereo mix / Both, flat stereo capture before EQ, Pause/Resume, auto-level or manual Mic/Stereo sliders, L/R meter, automatic MP3 save to `Music\LightAPO Recordings`.
- **Recordings**: recent files window with Play/Stop playback, Copy to clipboard (`Ctrl+V` in Discord/WhatsApp/Explorer) and scrollbar.
- **Tray**: Open app, EQ, Auto clip, Presets manager, Recorder submenu (Record/Stop, Pause/Resume, source, auto-level, recent recordings), Settings and Quit; record stop auto-copies the MP3 and shows a native notification; icon reflects EQ on/off and recording state.
- **Realtek**: front panel popup, mic volume/mute/boost/NS/AEC/format, jack retasking and recording mode.
- **Settings**: startup, minimize to tray, always on top, remember position, MPO toggle.
- **UI**: Windows 11-style light/dark, per-monitor DPI aware, native C++/Win32.

## Installation

- **Install**: run `LightAPO-Setup.exe` (admin). Upgrades preserve data.
- **Manual install**: elevated PowerShell: `.\scripts\install.ps1`.
- **Uninstall**: Settings > Apps, `%ProgramFiles%\LightAPO\Uninstall.exe --uninstall`, or `.\scripts\uninstall.ps1`.

## Requirements

Windows 10/11 x64. Admin/UAC required for install/uninstall. Compatible Realtek driver required for Microphone and Connectors pages. MPO toggle requires admin and a reboot.

## Screenshots

![LightAPO main window and presets window](docs/screenshots/collage-main.png)

![LightAPO settings, microphone and connectors pages](docs/screenshots/collage-pages.png)

## Build

Visual Studio with **Desktop development with C++** (x64). Version is defined in `src\common\app_version.h`.

- `.\scripts\build.bat` builds `build\LightAPO.dll`, `LightAPO.exe`, `LightAPO-Setup.exe`, test binaries.
- `.\scripts\release-local.ps1 -BackupDir <dir>` builds, runs tests, packages the release zip, updates the backup and installs the same build locally (accept UAC). Add `-NoInstall` to skip local install.
- Releases are built and published by the `Release` GitHub Actions workflow. Optional Authenticode signing: set repository secrets `WINDOWS_PFX_BASE64` (base64 PFX) and `WINDOWS_PFX_PASSWORD`; when present, the workflow signs `LightAPO.exe`/`LightAPO.dll`, rebuilds `LightAPO-Setup.exe` with the signed binaries, signs the setup, then packages, attests and publishes.

## License

MIT. See [LICENSE](LICENSE).

## Author

Daniel Khadour
