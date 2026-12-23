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
   - Settings, Connectors lists the sound card, or says that there is none, without errors.
2. **Non-admin user**
   - App runs without elevation.
   - Changing EQ, presets and tray toggles works.
   - Dragging the borders, maximizing and going back keeps everything in its place. The app opens again with the same size.
   - With two screens of different scale, moving the window from one to the other keeps the texts sharp.
   - With loud music, turning Preamp up and down until CLIP lights up does not crackle.
   - Close and open the app with changes without Save: they are still there, marked with `*`, and Revert removes them.
   - Settings, Help: Copy copies exactly the text on screen, without the name of the user.
3. **Upgrade**
   - Run Setup over an older installed version; data in `%ProgramData%\LightAPO` and custom profiles are preserved.
   - Legacy `%ProgramData%\LightEQ` migrates when `LightAPO` data does not exist.
   - Installed exe version matches the setup version and uninstaller version.
4. **Uninstall**
   - Run `Uninstall.exe`; app files, registry entries and APO registration are removed.
   - Presets and settings are kept or deleted as answered; recordings are always kept.
   - With Solo on in the mixer, the other apps are audible again afterwards.
   - An MPO change made from LightAPO is reverted.
   - Audio continues to work normally after reboot.
5. **Display and locale**
   - 100%, 125%, 150%, 200% DPI; the seven themes.
   - User with spaces/Unicode in the name; locale with decimal comma (comma or point accepted in config/UI).
6. **Sound**
   - The three modes change the sound, and a preset made in an older version sounds the same as before.
   - The meter and Spectrum follow the sound, and stop when it stops.
   - Volume, balance, mute and solo change only that app. Closing the mixer ends any solo.
   - Record PC audio, microphone and both, with a pause. The PC audio in the file has no equalizer.
   - Recordings: Play, Stop and Copy, then paste the file in another app.
7. **Network**
   - Offline: app starts normally, Check now shows a clear error, no crash or dialog loop.
   - Auto check runs at most once per 24 hours (HKCU\Software\LightAPO\UpdateLastCheck).
   - Proxy environment: WinHTTP honours system proxy settings.

## Hardware / tester matrix

Ask testers to paste the report of Settings, Help. It already has the Windows version, the output with its format, the sound cards and the Realtek driver. Ask also for:

- Setup type: motherboard Realtek, USB headset, HDMI/DisplayPort, Bluetooth.
- Whether the report says `Audio effect: installed and working` while something plays.

Minimum target coverage: one Realtek desktop, one laptop with AMD/Intel audio, one USB headset, one Bluetooth output, one non-Realtek-only machine.
