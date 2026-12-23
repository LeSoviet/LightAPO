@echo off
setlocal
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "VCVARS="
if defined VSINSTALLDIR if exist "%VSINSTALLDIR%VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%VSINSTALLDIR%VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (
    if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" (
        for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARS=%%V\VC\Auxiliary\Build\vcvars64.bat"
    )
)
if not defined VCVARS (
    for %%P in (
        "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
        "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
        "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
        "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
    ) do if not defined VCVARS if exist "%%~P" set "VCVARS=%%~P"
)
if not defined VCVARS (
    echo Visual Studio C++ build tools not found.
    exit /b 1
)
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
if not exist "%ROOT%\build" mkdir "%ROOT%\build"
if /I "%~1"=="setup" goto setup_only
rem "ui-test" builds only LightAPOTest.exe, the isolated copy used by src\tests\ui, with a made-up sound card.
set "GUI_ARGS=/Fe:LightAPO.exe"
set "GUI_AUDIO=..\src\gui\rtk_audio.cpp ..\src\gui\microphone.cpp ..\src\gui\audio_recorder.cpp ..\src\gui\audio_devices.cpp ..\src\gui\mixer_sessions.cpp"
if /I "%~1"=="ui-test" set "GUI_ARGS=/Fe:LightAPOTest.exe /DLIGHTAPO_TEST_INSTANCE"
if /I "%~1"=="ui-test" set "GUI_AUDIO=..\src\tests\fake_audio.cpp"
pushd "%ROOT%\resources"
rc /nologo /fo "%ROOT%\build\LightAPO.res" LightAPO.rc
if errorlevel 1 (popd & exit /b 1)
popd
pushd "%ROOT%\build"
if /I "%~1"=="ui-test" goto gui
cl /nologo /O2 /Zi /EHsc /W3 /MT /D_CRT_SECURE_NO_WARNINGS /I..\src\common /I..\src\apo /LD /Fe:LightAPO.dll ..\src\apo\LightAPO.cpp ..\src\apo\apo_engine.cpp ..\src\apo\limiter.cpp ..\src\apo\loudness.cpp ..\src\common\config_format.cpp ..\src\common\eq_modes.cpp /link /DEF:..\src\apo\LightAPO.def /DEBUG /SUBSYSTEM:WINDOWS /MACHINE:X64 /NODEFAULTLIB:atls.lib audiobaseprocessingobject.lib audioeng.lib audiomediatypecrt.lib legacy_stdio_definitions.lib ole32.lib oleaut32.lib advapi32.lib uuid.lib user32.lib
if errorlevel 1 (popd & exit /b 1)
:gui
cl /nologo /O2 /Zi /EHsc /W3 /MT /D_CRT_SECURE_NO_WARNINGS /I..\src\common /I..\src\gui %GUI_ARGS% ..\src\gui\eq_gui.cpp ..\src\gui\page_main.cpp ..\src\gui\page_eq.cpp ..\src\gui\spectrum.cpp ..\src\gui\page_settings.cpp ..\src\gui\page_help.cpp ..\src\gui\page_lists.cpp ..\src\gui\ui_kit.cpp %GUI_AUDIO% ..\src\gui\accessibility.cpp ..\src\gui\presets.cpp ..\src\gui\presets_logic.cpp ..\src\gui\diagnostics.cpp ..\src\gui\diagnostics_logic.cpp ..\src\gui\recordings.cpp ..\src\gui\page_mixer.cpp ..\src\gui\ui_text.cpp ..\src\gui\ui_theme.cpp ..\src\gui\tray.cpp ..\src\common\config_format.cpp ..\src\common\eq_modes.cpp ..\src\common\update_check.cpp ..\src\common\preset_utils.cpp LightAPO.res /link /SUBSYSTEM:WINDOWS /MACHINE:X64 user32.lib gdi32.lib comctl32.lib ole32.lib oleaut32.lib uuid.lib propsys.lib shell32.lib advapi32.lib shlwapi.lib uxtheme.lib oleacc.lib mfplat.lib mfreadwrite.lib mf.lib mfuuid.lib winmm.lib winhttp.lib dwrite.lib uiautomationcore.lib delayimp.lib /DELAYLOAD:UIAutomationCore.dll
if errorlevel 1 (popd & exit /b 1)
if /I "%~1"=="ui-test" (popd & goto done)
cl /nologo /O2 /Zi /EHsc /W3 /MT /D_CRT_SECURE_NO_WARNINGS /I..\src\common /I..\src\apo /I..\src\gui /Fe:test_engine.exe ..\src\tests\test_engine.cpp ..\src\apo\apo_engine.cpp ..\src\apo\limiter.cpp ..\src\apo\loudness.cpp ..\src\common\config_format.cpp ..\src\common\eq_modes.cpp ..\src\common\update_check.cpp ..\src\common\preset_utils.cpp ..\src\gui\presets_logic.cpp ..\src\gui\diagnostics_logic.cpp ..\src\gui\ui_theme.cpp /link /SUBSYSTEM:CONSOLE /MACHINE:X64
if errorlevel 1 (popd & exit /b 1)
cl /nologo /O2 /Zi /EHsc /W3 /MT /D_CRT_SECURE_NO_WARNINGS /I..\src\common /Fe:test_com.exe ..\src\tests\test_com.cpp /link /DEBUG /SUBSYSTEM:CONSOLE /MACHINE:X64 /NODEFAULTLIB:atls.lib audiomediatypecrt.lib ole32.lib user32.lib
if errorlevel 1 (popd & exit /b 1)
popd

:setup_only
pushd "%ROOT%"
rc /nologo /fo "%ROOT%\build\LightAPO-Setup.res" "src\setup\setup.rc"
if errorlevel 1 (popd & exit /b 1)
popd
pushd "%ROOT%\build"
cl /nologo /O2 /Zi /EHsc /W3 /MT /D_CRT_SECURE_NO_WARNINGS /I..\src\common /Fe:LightAPO-Setup.exe ..\src\setup\setup.cpp LightAPO-Setup.res /link /DEPENDENTLOADFLAG:0x800 /SUBSYSTEM:WINDOWS /MACHINE:X64 user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib
if errorlevel 1 (popd & exit /b 1)
popd
:done
echo BUILD_OK
