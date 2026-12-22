# Installs and uninstalls the real setup and checks that nothing is left behind.
# It changes the system and restarts the audio service: use a disposable machine.
param([switch]$AllowSystemChanges)
$ErrorActionPreference = "Stop"
if (-not $AllowSystemChanges -and -not $env:GITHUB_ACTIONS) {
    throw "This test installs LightAPO. Run it on a disposable machine with -AllowSystemChanges."
}
$setup = Join-Path $PSScriptRoot "..\..\build\LightAPO-Setup.exe"
$install = Join-Path $env:ProgramFiles "LightAPO"
$data = Join-Path $env:ProgramData "LightAPO"
$apo = "{71D47AA9-D7AF-41F5-AE25-1C079DF0E33A}"
$apoKey = "HKLM:\SOFTWARE\Classes\AudioEngine\AudioProcessingObjects\$apo"
$classKey = "HKLM:\SOFTWARE\Classes\CLSID\$apo"
$uninstallKey = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\LightAPO"
$runKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run"
$dwmKey = "HKLM:\SOFTWARE\Microsoft\Windows\Dwm"
$render = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render"

$failed = 0
function Check([bool]$ok, [string]$name) {
    if (-not $ok) { $script:failed++ }
    Write-Output ("{0} {1}" -f $(if ($ok) { "PASS" } else { "FAIL" }), $name)
}
function Run([string]$exe, [string]$arguments) {
    $p = Start-Process -FilePath $exe -ArgumentList $arguments -Wait -PassThru
    Check ($p.ExitCode -eq 0) "$(Split-Path $exe -Leaf) $arguments ends without errors"
}
function Test-Removed {
    Check (-not (Test-Path $install)) "the program folder is gone"
    Check (-not (Test-Path $apoKey)) "the audio component is unregistered"
    Check (-not (Test-Path $classKey)) "the COM class is unregistered"
    Check (-not (Test-Path $uninstallKey)) "the entry in Settings > Apps is gone"
    Check (-not (Test-Path "HKCU:\Software\LightAPO")) "user settings are gone"
    Check (-not (Get-ItemProperty $runKey -ErrorAction SilentlyContinue).LightAPO) "the startup entry is gone"
    Check (-not (Test-Path "$env:SystemRoot\Logs\LightAPO-install.log")) "the install log is gone"
    $attached = @(Get-ChildItem $render -Recurse -ErrorAction SilentlyContinue | Where-Object {
        $key = $_
        @($key.GetValueNames() | Where-Object { [string]$key.GetValue($_) -ieq $apo }).Count
    })
    Check ($attached.Count -eq 0) "no audio output points to LightAPO"
    Check ((Get-Service Audiosrv).Status -eq "Running") "the audio service is running"
}

Run $setup "--quiet"
Check (Test-Path "$install\LightAPO.dll") "the program is installed"
Check (Test-Path $apoKey) "the audio component is registered"
if ($failed) {
    Write-Output "Install log:"
    Get-Content "$env:SystemRoot\Logs\LightAPO-install.log" -ErrorAction SilentlyContinue
    foreach ($folder in "$env:SystemRoot\Logs", $data, $render) {
        $owner = if (Test-Path $folder) { (Get-Acl $folder).Owner } else { "(missing)" }
        Write-Output "Owner of ${folder}: $owner"
    }
    exit 1
}
New-Item -Force "HKCU:\Software\LightAPO" | Out-Null
Set-ItemProperty "HKCU:\Software\LightAPO" MpoDisabledByApp 1 -Type DWord
Set-ItemProperty $dwmKey OverlayTestMode 5 -Type DWord
if (-not (Test-Path $runKey)) { New-Item -Force $runKey | Out-Null }
Set-ItemProperty $runKey LightAPO "test"
Run "$install\Uninstall.exe" "--uninstall --quiet"
Test-Removed
Check ($null -eq (Get-ItemProperty $dwmKey).OverlayTestMode) "the MPO change made by the app is reverted"
Check (Test-Path "$data\profiles\Default.txt") "presets are kept by default"
Check (-not (Get-ChildItem $data -Filter "flat*.bin")) "captured audio is not kept"

Run $setup "--quiet"
Run "$install\Uninstall.exe" "--uninstall --quiet --remove-data"
Test-Removed
Check (-not (Test-Path $data)) "the data folder is gone when asked"
if ($failed) { exit 1 }
