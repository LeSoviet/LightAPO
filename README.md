<p align="center">
  <img src="docs/screenshots/icon.png" width="96" height="96" alt="LightAPO icon">
</p>
<h1 align="center">LightAPO</h1>
<p align="center">
  <strong>Native Windows audio toolkit in one lightweight Win32 app.</strong><br>
  31-band graphic EQ, scoped presets with snapshots, per-app mixer, output limiter, auto clip guard, MP3/MP4 recorder and Realtek controls.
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

Native Windows audio toolkit for sound control: 31-band graphic EQ, scoped presets with snapshots, per-app mixer, output limiter, auto clip guard, MP3/MP4 recorder and Realtek controls in one lightweight Win32 app.

## Demo

<p align="center">
  <img src="docs/screenshots/demo.gif" alt="LightAPO demo" width="640">
</p>

## Features

### EQ, presets and snapshots
- 31-band graphic EQ with preamp, low-shelf bass gain/frequency, power-icon bypass, live L/R peak meter with Max and limiter gain-reduction readout.
- Automatic clip guard (`CLIP`, on by default): turns down the preamp when playback clips without overwriting your manual preamp setting; it pauses while the limiter is active and turning it off restores your manual preamp.
- Presets can store EQ + auto clip, the mixer (per-app volume, pan, mute and master output) and the limiter. `Settings > Preset contents` chooses what Save writes: `EQ | EQ + Mixer | EQ + Mixer + Limiter`. Loading a preset applies everything it contains.
- Built-in and custom presets with a two-column Presets window (your presets and default presets), user preset delete and a Snapshots view; selecting a preset or snapshot closes Presets and returns to main.
- Save/Discard icons appear only when something differs from the saved preset, and disappear again when you return to the saved value (EQ, clip, mixer and limiter).
- Bundled default presets ship with auto clip on and limiter off.

### Mixer and limiter
- Per-app volume (0–100%), pan, mute and solo on the default output; solo temporarily mutes other apps and restores them on exit, even after a crash.
- Master Windows output volume and soft limiter (off by default): ceiling, 1.5/3/6 ms lookahead and automatic or manual release.
- Mixer has its own preset selector and shares Save/Discard with main; master and per-app values can be saved in presets (solo is never stored). Output dBFS readout matches the main peak meter.

### Recorder
- `Recorder setup` window (opened from the Recorder `Setup` button; embedded in main when `Open windows inside the main window` is on):
  - Source triple switch: `Stereo mix | Microphone | Stereo mix + Microphone`.
  - `Application audio` selector: the chosen app replaces the stereo mix (app alone, or app + microphone). Requires Windows 11.
  - `Auto-level mic + stereo mix` switch (off by default) or manual Mic/Stereo level sliders.
  - `Apply EQ`: off records the original audio before the EQ (flat, default); on records the equalized output of the default device.
  - `Output format`: MP3 (default, plays everywhere) or MP4 (audio with a static black video frame, ready to share on X/Twitter and also plays on Discord and WhatsApp).
- Recorder card: Record/Pause, timer, REC/PAUSED status, manual level sliders and L/R input meter.
- Recordings saved to `Music\LightAPO Recordings`; Recent recordings window lists MP3 and MP4 files with Copy to clipboard and Play/Stop.
- Pause/Resume continues the same file; finished recordings are copied to the clipboard and announced with a Windows notification (`Ctrl+V` to paste).
- Global hotkey `Ctrl+Alt+R` starts and stops recording.

### Realtek
- Microphone volume, mute, boost, noise suppression, echo cancellation and format.
- Front-panel popup, jack retasking and recording-device mode. Requires a compatible Realtek driver.

### Settings and desktop integration
- Windows 11-style light/dark theme following the Windows accent, per-monitor DPI aware.
- Settings page: audio driver info with Microphone/Connectors shortcuts; switches for front-panel popup, MPO, startup, minimize to tray, always on top, start minimized, remember position, automatic update checks and `Open windows inside the main window`; `Preset contents` scope switch; merged `Updates & diagnostics` card with `Check now`/`Update now` and `Copy report`.
- Presets, Recordings, Mixer and Recorder setup open as separate windows or embedded children inside the main window (`Open windows inside the main window`).
- Update check uses GitHub Releases at most once a day and opens the release page; diagnostics copies a system report with user paths redacted.
- Tray icon with a custom quick panel on left click: header with version/status, EQ On/Bypassed, preset previous/next, TONE sliders (preamp, bass gain, bass frequency), Auto clip, Record/Stop and Pause/Resume, and Discard changes with inline Yes/No confirmation, plus Open LightAPO and Refresh. Double-click opens the full window; right-click opens the tray menu (Show quick panel toggle, Open LightAPO, EQ, Auto clip, presets, recorder, limiter, mixer, settings, quit). Opening the quick panel never opens the main window; with Show quick panel off, left click does nothing.

## Download

Download `LightAPO-Setup.exe` from [Releases](https://github.com/LightSuite/LightAPO/releases/latest) and run it. The custom Windows 11-style setup shows version/details, **detects active playback devices and their audio driver (OK or warning)**, lets you pick Desktop/Start Menu shortcuts and launch, then opens a second step to choose the **injection target**: **All playback devices** or **Selected output device** (the choice is persisted and preloaded on the next run). UAC is required on Install; the elevated process continues automatically and shows the result page. Clicking **Finish** opens LightAPO when Launch is checked; closing the result page without Finish does not launch it, and silent (`--quiet`) installs never launch the app.

- Installs to `%ProgramFiles%\LightAPO` with the selected shortcuts and an **Installed apps** entry; the uninstaller uses the same custom UI with a remove-data confirmation.
- Data is stored in `%ProgramData%\LightAPO`; legacy `%ProgramData%\LightEQ` is migrated automatically.
- Headless automation is preserved: `LightAPO-Setup.exe --quiet`, `Uninstall.exe --uninstall --quiet [--remove-data]`, `--extract <dir>`.
- The manual package `LightAPO-v*-win64.zip` contains the setup, binaries, scripts, resources, screenshots and source.

## Installation

| Action | How |
| --- | --- |
| Install or upgrade | Run `LightAPO-Setup.exe` and pick the injection target in step 2 |
| Manual install (elevated) | `.\scripts\install.ps1 [-Target all\|selected -TargetEndpoint "<GUID>"] [-NoDesktop] [-NoStartMenu]` |
| Uninstall | Settings > Apps, or `.\scripts\uninstall.ps1`. It asks whether to keep presets and settings (`-RemoveData` deletes them) |

## Compatibility and limitations

| Area | Support |
| --- | --- |
| Operating system | Windows 10 22H2 and Windows 11, x64 only (ARM64 is not supported) |
| Windows N/KN | Install the Media Feature Pack for Media Foundation MP3/MP4 recording |
| Audio path | Shared-mode only; exclusive-mode and ASIO streams bypass the APO (Microsoft-documented behavior) |
| Recorder | WASAPI loopback is shared-mode only and cannot capture DRM-protected content |
| New audio endpoints | With **All playback devices**, headsets, USB, Bluetooth or HDMI/DisplayPort outputs connected after installation need Setup re-run (or manual repair) to attach the APO; with **Selected output device** only the chosen endpoint is configured and other LightAPO-managed endpoints are detached |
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
