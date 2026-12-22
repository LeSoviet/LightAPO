# Testing Checklist

This checklist covers what can be verified without physical hardware and what requires real machines or testers.

## Automated (CI and local)

- `scripts\build.bat` ends with `BUILD_OK` on a clean Windows runner (GitHub Actions `windows-latest`).
- `build\test_engine.exe` passes (frequency response, limits, invalid input, bypass and config parsing).
- `build\test_com.exe` passes from the `build` directory (APO COM exports and offline processing).
- `scripts\build.bat ui-test`, then `dotnet run --project src\tests\ui -c Release -- .` ends with `UI_TESTS_OK` (needs a .NET SDK, 8 or newer).
- Update check and diagnostics never require admin rights and never block the UI.
- By hand: with Narrator on, Tab through the main window and every page; each control says its name and value.

## Clean Windows VM (no Visual Studio, no Realtek)

Use Hyper-V or VMware with snapshots; repeat for Windows 10 and the latest Windows 11.

1. **Install**
   - Run `LightAPO-Setup.exe` as admin; accept UAC.
   - Desktop shortcut exists and points to `%ProgramFiles%\LightAPO\LightAPO.exe`.
   - App launches, window title shows `LightAPO v<version>`.
   - More page shows `Audio driver` as not detected without errors and every button remains responsive.
2. **Non-admin user**
   - App runs without elevation.
   - Changing EQ, presets and tray toggles works.
   - More -> Copy report works; report is redacted to `%USERPROFILE%`.
3. **Upgrade**
   - Run Setup over an older installed version; data in `%ProgramData%\LightAPO` and custom profiles are preserved.
   - Legacy `%ProgramData%\LightEQ` migrates when `LightAPO` data does not exist.
   - Installed exe version matches the setup version and uninstaller version.
4. **Uninstall**
   - Run `Uninstall.exe`; app files, registry entries and APO registration are removed.
   - Presets and settings are kept or deleted as answered; recordings are always kept.
   - With solo active in the mixer, the other apps are audible again afterwards.
   - An MPO change made from LightAPO is reverted.
   - Audio continues to work normally after reboot.
5. **Display and locale**
   - 100%, 125%, 150%, 200% DPI; light and dark theme.
   - User with spaces/Unicode in the name; locale with decimal comma (comma or point accepted in config/UI).
6. **Network**
   - Offline: app starts normally, Check now shows a clear error, no crash or dialog loop.
   - Auto check runs at most once per 24 hours (HKCU\Software\LightAPO\UpdateLastCheck).
   - Proxy environment: WinHTTP honours system proxy settings.

## Hardware / tester matrix

Ask testers to fill the diagnostics report (More -> Copy report) and include:

- Windows version and build.
- Audio device and driver name/version.
- Active endpoint format (sample rate, bit depth).
- Setup type: motherboard Realtek, USB headset, HDMI/DisplayPort, Bluetooth.
- Whether the endpoint shows `LightAPO=yes` in the diagnostics report.

Minimum target coverage: one Realtek desktop, one laptop with AMD/Intel audio, one USB headset, one Bluetooth output, one non-Realtek-only machine.
