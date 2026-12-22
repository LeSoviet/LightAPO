$ErrorActionPreference = "Stop"

$InstallDir = Join-Path $env:ProgramFiles "LightAPO"
$DataDir = Join-Path $env:ProgramData "LightAPO"
$LegacyDataDir = Join-Path $env:ProgramData "LightEQ"
$ApoClsid = "{71D47AA9-D7AF-41F5-AE25-1C079DF0E33A}"
$EqPreClsid = "{EACD2258-FCAC-4FF4-B36D-419E924A6D79}"
$EqPostClsid = "{EC1CC9CE-FAED-4822-828A-82A81A6F018F}"
$FallbackChild = "{C9453E73-8C5C-4463-9984-AF8BAB2F5447}"
$FxBase = "{d04e05a6-594b-4fb6-a80d-01af5eed7d1d}"
$SfxName = "$FxBase,5"
$EfxName = "$FxBase,7"
$DisableSysFxName = "{1da5d803-d492-4edd-8c23-e0c0ffee7f0e},5"
$EfxModesName = "{d3993a3f-99c2-4402-b5ec-a92a0367664b},7"

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Run this script as Administrator."
}

trap {
    Write-Output ("ERROR: " + ($_ | Out-String))
    try {
        if ((Get-Service -Name Audiosrv).Status -ne "Running") { Start-Service -Name Audiosrv }
    } catch {}
    exit 1
}

function Set-RegistryValue([string]$subKey, [string]$name, $value, [Microsoft.Win32.RegistryValueKind]$kind) {
    $rights = [System.Security.AccessControl.RegistryRights]::SetValue -bor [System.Security.AccessControl.RegistryRights]::QueryValues
    $key = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey(
        $subKey,
        [Microsoft.Win32.RegistryKeyPermissionCheck]::ReadWriteSubTree,
        $rights)
    if (-not $key) { throw "Cannot open registry key $subKey" }
    try {
        $key.SetValue($name, $value, $kind)
    } finally {
        $key.Close()
    }
}

function Remove-RegistryValue([string]$subKey, [string]$name) {
    $rights = [System.Security.AccessControl.RegistryRights]::SetValue -bor [System.Security.AccessControl.RegistryRights]::QueryValues
    $key = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey(
        $subKey,
        [Microsoft.Win32.RegistryKeyPermissionCheck]::ReadWriteSubTree,
        $rights)
    if (-not $key) { return }
    try {
        $key.DeleteValue($name, $false)
    } finally {
        $key.Close()
    }
}

$backupPath = Join-Path $DataDir "backup.json"
if (-not (Test-Path -LiteralPath $backupPath)) {
    $legacyBackup = Join-Path $LegacyDataDir "backup.json"
    if (Test-Path -LiteralPath $legacyBackup) { $backupPath = $legacyBackup }
}
if (Test-Path $backupPath) {
    $backup = Get-Content $backupPath -Raw | ConvertFrom-Json
    $renderRoot = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render"
    foreach ($p in $backup.PSObject.Properties) {
        $guid = $p.Name
        $fxPath = Join-Path $renderRoot "$guid\FxProperties"
        if (-not (Test-Path $fxPath)) { continue }
        $entry = $p.Value
        $fxSubKey = "SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render\$guid\FxProperties"
        $restore5 = if ($entry.value5 -ieq $EqPreClsid) { $FallbackChild } else { $entry.value5 }
        $restore7 = if (($entry.value7 -ieq $EqPostClsid) -or ($entry.value7 -ieq $ApoClsid)) { $null } else { $entry.value7 }
        if ($restore5) {
            Set-RegistryValue $fxSubKey $SfxName ([string]$restore5) ([Microsoft.Win32.RegistryValueKind]::String)
        }
        if ($restore7) {
            Set-RegistryValue $fxSubKey $EfxName ([string]$restore7) ([Microsoft.Win32.RegistryValueKind]::String)
        } else {
            Remove-RegistryValue $fxSubKey $EfxName
        }
        # Backups from older versions have no efxModesHad; leave the value untouched.
        if ($entry.PSObject.Properties.Name -contains "efxModesHad") {
            if ($entry.efxModesHad) {
                $modesKind = [Microsoft.Win32.RegistryValueKind]$entry.efxModesKind
                $modesValue = [string]@($entry.efxModes)[0]
                if ($modesKind -eq "MultiString") { $modesValue = [string[]]@($entry.efxModes) }
                Set-RegistryValue $fxSubKey $EfxModesName $modesValue $modesKind
            } else {
                Remove-RegistryValue $fxSubKey $EfxModesName
            }
        }
        if ($entry.disableSysFxHad) {
            Set-RegistryValue $fxSubKey $DisableSysFxName ([int]$entry.disableSysFx) ([Microsoft.Win32.RegistryValueKind]::DWord)
        }
        Write-Output "Restored endpoint $guid"
    }
} else {
    Write-Output "No backup.json found; skipping endpoint restoration."
}

$audioWasRunning = (Get-Service -Name Audiosrv).Status -eq "Running"
if ($audioWasRunning) { Stop-Service -Name Audiosrv -Force }
Get-Process LightAPO,LightEQ -ErrorAction SilentlyContinue | Stop-Process -Force
$dll = Join-Path $InstallDir "LightAPO.dll"
if (Test-Path $dll) {
    Start-Process -FilePath "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList "/s /u `"$dll`"" -Wait | Out-Null
}
$desktop = [Environment]::GetFolderPath("Desktop")
if ($desktop) {
    $linkPath = Join-Path $desktop "LightAPO.lnk"
    if (Test-Path $linkPath) { Remove-Item $linkPath -Force }
}
Remove-ItemProperty -Path "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run" -Name "LightAPO" -ErrorAction SilentlyContinue
$uninstallKey = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\LightAPO"
if (Test-Path $uninstallKey) { Remove-Item $uninstallKey -Recurse -Force -ErrorAction SilentlyContinue }
foreach ($file in @("LightAPO.exe", "LightAPO.dll", "Uninstall.exe")) {
    $path = Join-Path $InstallDir $file
    if (Test-Path $path) { Remove-Item $path -Force -ErrorAction SilentlyContinue }
}
if (Test-Path $InstallDir) { Remove-Item $InstallDir -Recurse -Force -ErrorAction SilentlyContinue }
# flat*.bin files hold captured audio; config and presets are kept.
foreach ($dir in @($DataDir, $LegacyDataDir)) {
    Remove-Item -LiteralPath (Join-Path $dir "flat.bin") -Force -ErrorAction SilentlyContinue
    Get-ChildItem -LiteralPath $dir -Filter "flat-*.bin" -Force -ErrorAction SilentlyContinue |
        Remove-Item -Force -ErrorAction SilentlyContinue
}
Restart-Service -Name Audiosrv -Force
Write-Output "Uninstalled LightAPO APO. Audio service restarted."
