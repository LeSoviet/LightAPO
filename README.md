# LightAPO

A lightweight, native Windows Audio Processing Object (APO) with its own Win32 control panel: a system-wide 31-band equalizer, presets and history, a tray icon, and extra Realtek audio controls without needing Equalizer APO, Peace or Realtek Audio Console.

Built in C++ with the Windows Audio Engine and Win32 APIs. No Electron, no .NET runtime, no third-party dependencies.

## Download

Download `LightAPO-Setup.exe` from [Releases](https://github.com/LeSoviet/LightAPO/releases/latest), run it and accept the administrator prompt. The installer copies the files, registers the APO, creates a desktop shortcut and adds LightAPO to **Installed apps**.

A manual package (`LightAPO-v*-win64.zip`) is also available with the same setup executable, binaries, scripts, resources, screenshots and source.

## Screenshots

![LightAPO main window](docs/screenshots/main-window.png)

![LightAPO settings](docs/screenshots/settings.png)

![LightAPO microphone page](docs/screenshots/microphone.png)

![LightAPO connectors page](docs/screenshots/connectors.png)

## Features

- **31-band graphic EQ** (20 Hz to 20 kHz) with a live peak meter.
- **Preamp**, **bass gain** and **bass frequency** controls.
- **Presets** with save, save as, rename and delete, plus automatic EQ history snapshots.
- **System tray** icon with quick enable/disable and preset switching.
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

- Copies `LightAPO.dll` and `LightAPO.exe` to `C:\Program Files\LightAPO`.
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

After installation, launch `C:\Program Files\LightAPO\LightAPO.exe` or the desktop shortcut. For automatic startup, enable **Start with Windows (minimized)** in Settings.

### Upgrading

Run the new `LightAPO-Setup.exe` over the existing installation. Existing presets, profiles, history and settings are preserved.

### Uninstall

Open **Settings > Apps > Installed apps**, find **LightAPO** and choose **Uninstall** (or run `C:\Program Files\LightAPO\Uninstall.exe --uninstall`). You can also run from an elevated PowerShell in the extracted release folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\uninstall.ps1
```

Uninstall restores the original endpoint properties from `backup.json`, unregisters the APO, removes the desktop shortcut and restarts the audio service.

## Usage

- Use the sliders to adjust preamp, bass gain, bass frequency and each EQ band. Changes apply immediately to the system audio.
- Use the preset dropdown for saved EQ curves; the preset menu also handles save, save as, rename, delete and history.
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
    ├── gui\                   Win32 UI, tray icon and Realtek audio backend
    ├── setup\                 self-contained installer executable
    └── tests\                 engine and COM tests
```

## Notes

- Runtime data (config, profiles, history, meter file and installer backup) is stored in `C:\ProgramData\LightEQ`. The folder name is kept for compatibility with earlier builds.
- Settings are stored per user under `HKCU\Software\LightAPO`.
- The Realtek controls use the Realtek COM policy/config interfaces directly; no Realtek Audio Console installation is required.
- DDC/CI monitor control is a separate project: [LightMonitor](https://github.com/LeSoviet/LightMonitor).

## License

MIT. See [LICENSE](LICENSE).
