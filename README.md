# LightAPO

**Author:** Daniel Khadour

LightAPO is a lightweight, native Windows audio toolkit that brings together in one app what normally requires four separate tools:

- **Equalizer APO** — system-wide Audio Processing Object with a 31-band graphic EQ.
- **Peace** — presets, history snapshots, modern UI and tray controls.
- **Realtek Audio Console controls** — front panel popup, microphone effects/format, jack retasking and recording device mode.
- **Free PC Audio Recorder** — microphone/stereo-mix recording, MP3 auto-save, pause/resume, visualizer, flat pre-EQ capture and recent recordings.

Built in C++ with the Windows Audio Engine and Win32 APIs. No Electron, no .NET runtime, no third-party dependencies.

## Download

Download `LightAPO-Setup.exe` from [Releases](https://github.com/LeSoviet/LightAPO/releases/latest), run it and accept the administrator prompt. The installer copies the files, registers the APO, creates a desktop shortcut and adds LightAPO to **Installed apps**.

A manual package (`LightAPO-v*-win64.zip`) is also available with the same setup executable, binaries, scripts, resources, screenshots and source.

## Demo

![LightAPO demo](docs/screenshots/demo.gif)

## Screenshots

![LightAPO main window and presets window](docs/screenshots/collage-main.png)

![LightAPO settings, microphone and connectors pages](docs/screenshots/collage-pages.png)

![LightAPO recorder module and recent recordings](docs/screenshots/collage-recorder.png)

## Features

- **31-band graphic EQ** (20 Hz to 20 kHz) with a live peak meter.
- **Preamp**, **bass gain** and **bass frequency** controls.
- **Presets window** to apply, save, save as, rename and delete presets, and restore automatic EQ history snapshots. Includes standard presets (Dance, Rock, Pop, Jazz, Classical) and tuned presets (Warm Bass, Bass Clarity, Late Night).
- **Bypass** button next to Settings for instant A/B comparison of EQ on/off.
- **Auto clip guard**: click the CLIP button to enable/disable automatic preamp reduction while clipping.
- **System tray** icon with quick enable/disable and preset switching; the icon turns gray when EQ is off and shows a red dot while recording.
- **Sound Recorder** module on the main window (below the peak meter):
  - Record from **Microphone**, **Stereo mix (system audio)** or **Microphone + Stereo mix**.
  - Flat stereo capture: records the system audio **before the EQ**, so replaying the MP3 does not double the EQ curve.
  - **Pause / Resume** and timer.
  - Optional **Auto-level mic + stereo mix** so the microphone matches the music level.
  - Manual **Mic** and **Stereo** volume sliders (-24 dB to +24 dB); dragging either one turns auto-level off and switches to manual mode.
  - Live **L/R recording level meter** with dB scale.
  - Automatic MP3 save on Stop (44.1 kHz stereo, 128 kbps) to `Music\LightAPO Recordings`.
  - **Recordings** window listing recent files; click one to copy the file to the clipboard (`Ctrl+V` in Discord, WhatsApp or Explorer).
  - Tray menu **Record / Stop recording**: stopping from the tray saves the MP3, copies it to the clipboard and shows a native Windows notification.
- **Settings page**:
  - Disable the Realtek front panel popup.
  - Disable MPO (Multi-Plane Overlay) with a restart prompt.
  - Start with Windows (minimized).
  - Minimize to tray on close.
  - Always on top.
  - Start minimized to tray.
  - Remember window position.
- **Microphone page** (Realtek): volume, mute, boost, noise suppression, acoustic echo cancellation, default format and reset.
- **Connectors page** (Realtek): jack retasking and recording device separation.
- **Windows 11-style light/dark UI**, per-monitor DPI aware.
- **One-click setup executable** with desktop shortcut, per-user uninstall entry and manual script fallback.

## Requirements

- Windows 10 or Windows 11 (x64).
- Administrator approval (UAC) to install or uninstall the APO (audio service restart required).
- Core EQ works with any playback endpoint that supports APO effects.
- Microphone and Connectors pages require a compatible Realtek audio driver.
- Disabling MPO requires administrator rights and a reboot to take effect.

## Installation

1. Download `LightAPO-Setup.exe`.
2. Double-click it and accept the UAC prompt.
3. Wait for the installer to finish. It creates a **LightAPO** shortcut on the desktop.

The setup executable embeds the application and runs the install script automatically. It:

- Copies `LightAPO.dll` and `LightAPO.exe` to `%ProgramFiles%\LightAPO`.
- Registers the APO with COM.
- Attaches the APO to endpoints previously configured for Equalizer APO or LightAPO; on a clean system it attaches to active playback endpoints.
- Saves the original endpoint values to `backup.json` so uninstall can restore them.
- Creates the desktop shortcut and installs `Uninstall.exe`.
- Restarts the Windows audio service and creates the runtime data folder with the default config and bundled profiles.

### Manual install

If you prefer the scripts, extract the release zip and run from an elevated PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\install.ps1
```

The script performs the same installation and also creates the desktop shortcut.

After installation, launch `%ProgramFiles%\LightAPO\LightAPO.exe` or the desktop shortcut. For automatic startup, enable **Start with Windows (minimized)** in Settings.

### Upgrading

Run the new `LightAPO-Setup.exe` over the existing installation. Existing presets, profiles, history and settings are preserved.

### Uninstall

Open **Settings > Apps > Installed apps**, find **LightAPO** and choose **Uninstall** (or run `%ProgramFiles%\LightAPO\Uninstall.exe --uninstall`). You can also run from an elevated PowerShell in the extracted release folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\uninstall.ps1
```

Uninstall restores the original endpoint properties from `backup.json`, unregisters the APO, removes the desktop shortcut and restarts the audio service.

## Usage

- Use the sliders to adjust preamp, bass gain, bass frequency and each EQ band. Changes apply immediately to the system audio.
- Use the preset dropdown for saved EQ curves; the preset menu also handles save, save as, rename, delete and history.
- Use the **Recorder** panel below the peak meter: choose the source from **Source**, press **Record**, use **Pause / Resume**, and press **Stop** to save the MP3 automatically. **Recordings** opens the recent files list; click a file to copy it to the clipboard.
- Click **Settings** for startup, tray, always-on-top, Realtek popup and MPO options.
- From Settings, open **Microphone** or **Connectors** for the Realtek-specific controls.
- Close the window to keep LightAPO in the tray (if enabled), or use the tray menu to enable/disable the EQ, switch presets, show the window or quit.
- Toggle states always reflect the live registry/system state.

## Command-line tests

After building, the test binaries are in `build\`:

```powershell
.\build\test_engine.exe
.\build\test_com.exe
```

## Building

Requirements:

- Visual Studio with the **Desktop development with C++** workload (MSVC x64 + Windows SDK).
- `rc.exe` and `cl.exe` on the developer command prompt environment.

Run:

```powershell
.\scripts\build.bat
```

Build outputs:

```text
build\LightAPO.dll       APO COM DLL
build\LightAPO.exe       Win32 control panel
build\LightAPO-Setup.exe self-contained installer
build\test_engine.exe    DSP/engine test
build\test_com.exe       APO COM test
```

## Project structure

```text
LightAPO\
├── build\                     generated binaries and test executables
├── docs\screenshots\          README screenshots
├── resources\
│   ├── LightAPO.rc            Win32 resources
│   ├── lightapo.ico           application icon
│   ├── default_config.txt     default EQ configuration
│   └── profiles\              bundled EQ profiles
├── scripts\
│   ├── build.bat              MSVC build script
│   ├── install.ps1            admin installer (APO registration + endpoint setup)
│   └── uninstall.ps1          admin uninstaller
└── src\
    ├── apo\                   APO DLL, DSP engine and exports
    ├── common\                config parser/writer and shared meter struct
    ├── gui\                   Win32 UI, tray icon, Realtek backend and audio recorder
    ├── setup\                 self-contained installer executable
    └── tests\                 engine and COM tests
```

## Notes

- Runtime data (config, profiles, history, meter file, flat-capture buffer and installer backup) is stored in `%ProgramData%\LightAPO`. Installations upgrading from older builds migrate files from the legacy `%ProgramData%\LightEQ` folder automatically.
- Settings are stored per user under `HKCU\Software\LightAPO`.
- Flat recording uses a shared pre-EQ ring buffer published by the APO; if the buffer is unavailable (APO not loaded), the recorder falls back to standard WASAPI loopback.
- Recordings are saved automatically in `Music\LightAPO Recordings` as timestamped MP3 files.
- The Realtek controls use the Realtek COM policy/config interfaces directly; no Realtek Audio Console installation is required.
- DDC/CI monitor control is a separate project: [LightMonitor](https://github.com/LeSoviet/LightMonitor).

## License

MIT. See [LICENSE](LICENSE).
