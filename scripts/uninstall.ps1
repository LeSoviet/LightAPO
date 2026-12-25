param([switch]$RemoveData)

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

# Deletes a file or folder. A junction or symbolic link is removed without following it.
function Remove-Tree([string]$path) {
    $item = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    if (-not $item) { return }
    $isLink = ($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0
    if (-not $item.PSIsContainer) {
        if (-not $isLink) { $item.Attributes = [System.IO.FileAttributes]::Normal }
        [System.IO.File]::Delete($path)
        return
    }
    if (-not $isLink) {
        foreach ($child in @(Get-ChildItem -LiteralPath $path -Force)) { Remove-Tree $child.FullName }
    }
    [System.IO.Directory]::Delete($path)
}

# The audio service can hold the DLL for a moment after it stops.
function Remove-TreeWithRetry([string]$path) {
    for ($try = 1; ; $try++) {
        try {
            Remove-Tree $path
            return
        } catch {
            if ($try -ge 20) { throw }
            Start-Sleep -Milliseconds 250
        }
    }
}

# backup.json is in a folder any user can write, so only identifiers are accepted from it.
function Test-GuidText($text) {
    return [string]$text -match '^\{[0-9A-Fa-f]{8}(-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}\}$'
}

$backupPath = Join-Path $DataDir "backup.json"
if (-not (Test-Path -LiteralPath $backupPath)) {
    $legacyBackup = Join-Path $LegacyDataDir "backup.json"
    if (Test-Path -LiteralPath $legacyBackup) { $backupPath = $legacyBackup }
}
$renderRoot = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render"
$backup = $null
if (Test-Path $backupPath) {
    try {
        $backup = Get-Content $backupPath -Raw | ConvertFrom-Json
    } catch {
        Write-Output "backup.json is damaged; endpoints will only be detached."
    }
}
if ($backup) {
    foreach ($p in $backup.PSObject.Properties) {
        $guid = $p.Name
        if (-not (Test-GuidText $guid)) { continue }
        try {
            $fxPath = Join-Path $renderRoot "$guid\FxProperties"
            if (-not (Test-Path $fxPath)) { continue }
            $entry = $p.Value
            $fxSubKey = "SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render\$guid\FxProperties"
            $restore5 = if ($entry.value5 -ieq $EqPreClsid) { $FallbackChild } else { $entry.value5 }
            $restore7 = if (($entry.value7 -ieq $EqPostClsid) -or ($entry.value7 -ieq $ApoClsid)) { $null } else { $entry.value7 }
            if (Test-GuidText $restore5) {
                Set-RegistryValue $fxSubKey $SfxName ([string]$restore5) ([Microsoft.Win32.RegistryValueKind]::String)
            }
            if (Test-GuidText $restore7) {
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
        } catch {
            Write-Output "Endpoint $guid could not be fully restored: $($_.Exception.Message)"
        }
    }
}
# Endpoints missing from the backup must not keep pointing to a component that is going away.
foreach ($ep in @(Get-ChildItem $renderRoot -ErrorAction SilentlyContinue)) {
    $guid = $ep.PSChildName
    $fx = Get-Item (Join-Path $ep.PSPath "FxProperties") -ErrorAction SilentlyContinue
    if ($fx -and ([string]$fx.GetValue($EfxName) -ieq $ApoClsid)) {
        Remove-RegistryValue "SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render\$guid\FxProperties" $EfxName
        Write-Output "Detached endpoint $guid"
    }
}

$audioWasRunning = (Get-Service -Name Audiosrv).Status -eq "Running"
if ($audioWasRunning) { Stop-Service -Name Audiosrv -Force }
Get-Process LightAPO,LightEQ -ErrorAction SilentlyContinue | Stop-Process -Force
$dll = Join-Path $InstallDir "LightAPO.dll"
if (Test-Path $dll) {
    Start-Process -FilePath "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList "/s /u `"$dll`"" -Wait | Out-Null
}
foreach ($folder in @("Desktop", "Programs")) {
    $dir = [Environment]::GetFolderPath($folder)
    if ($dir) {
        $linkPath = Join-Path $dir "LightAPO.lnk"
        if (Test-Path $linkPath) { Remove-Item $linkPath -Force }
    }
}

# Settings of every signed-in user, because the administrator may be a different account.
$users = [Microsoft.Win32.Registry]::Users
$mpoByApp = $false
foreach ($sid in @($users.GetSubKeyNames() | Where-Object { $_ -match '^S-1-(5-21|12-1)-[\d-]+$' })) {
    $appKey = $users.OpenSubKey("$sid\Software\LightAPO")
    if ($appKey) {
        if ($appKey.GetValue("MpoDisabledByApp") -eq 1) { $mpoByApp = $true }
        $appKey.Close()
        $users.DeleteSubKeyTree("$sid\Software\LightAPO", $false)
    }
    $runKey = $users.OpenSubKey("$sid\Software\Microsoft\Windows\CurrentVersion\Run", $true)
    if ($runKey) {
        $runKey.DeleteValue("LightAPO", $false)
        $runKey.Close()
    }
}
$dwmKey = "HKLM:\SOFTWARE\Microsoft\Windows\Dwm"
if ($mpoByApp -and (Get-ItemProperty $dwmKey -ErrorAction SilentlyContinue).OverlayTestMode -eq 5) {
    Remove-ItemProperty $dwmKey -Name OverlayTestMode
    Write-Output "MPO restored; it applies after restarting Windows."
}

Remove-TreeWithRetry $InstallDir
if ($RemoveData) {
    Remove-TreeWithRetry $DataDir
    Remove-TreeWithRetry $LegacyDataDir
} else {
    # Keep presets, history and settings. flat*.bin files hold captured audio.
    foreach ($dir in @($DataDir, $LegacyDataDir)) {
        foreach ($pattern in @("flat*.bin", "meter.bin", "*.log", "*.log.old", "*.tmp", "backup.json")) {
            Get-ChildItem -LiteralPath $dir -Filter $pattern -Force -ErrorAction SilentlyContinue |
                ForEach-Object { Remove-Tree $_.FullName }
        }
    }
}
Remove-Tree (Join-Path $env:SystemRoot "Logs\LightAPO-install.log")
$uninstallKey = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\LightAPO"
if (Test-Path $uninstallKey) { Remove-Item $uninstallKey -Recurse -Force }
if (Test-Path "HKLM:\SOFTWARE\LightAPO") { Remove-Item "HKLM:\SOFTWARE\LightAPO" -Recurse -Force }
if ($audioWasRunning) { Start-Service -Name Audiosrv }
Write-Output "Uninstalled LightAPO APO. Audio service restarted."
