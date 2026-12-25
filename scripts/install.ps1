param(
    [string]$Target = "all",
    [string]$TargetEndpoint = "",
    [switch]$NoDesktop,
    [switch]$NoStartMenu
)

$ErrorActionPreference = "Stop"

$SourceDir = Split-Path $PSScriptRoot -Parent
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
$DefaultMode = "{C18E2F7E-933D-4965-B7D1-1EEF228D2AF3}"

function Test-GuidText($text) {
    return [string]$text -match '^\{[0-9A-Fa-f]{8}(-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}\}$'
}

$SelectedTargetGuid = ""
if ($Target -ieq "selected") {
    if (-not (Test-GuidText $TargetEndpoint)) {
        throw "Invalid target output device."
    }
    $SelectedTargetGuid = $TargetEndpoint
} elseif ($Target -ine "all") {
    throw "Invalid injection target: $Target"
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Run this script as Administrator."
}

function Assert-NoReparsePoint([string]$path, [string]$label) {
    $item = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    if (-not $item) { return }
    if (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
        throw "$label must not be a junction or symbolic link: $path"
    }
}

function Assert-AdminOwnedDirectory([string]$path, [string]$label) {
    $item = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    if (-not $item) { return }
    if (-not $item.PSIsContainer) {
        throw "$label is not a directory: $path"
    }
    if (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
        throw "$label must not be a junction or symbolic link: $path"
    }
    $acl = Get-Acl -LiteralPath $path
    $ownerSid = $null
    try {
        $ownerSid = (New-Object System.Security.Principal.NTAccount($acl.Owner)).Translate(
            [System.Security.Principal.SecurityIdentifier]).Value
    } catch {
        throw "Cannot determine the owner of $label ($path): $($acl.Owner)"
    }
    if ($ownerSid -ne "S-1-5-32-544" -and $ownerSid -ne "S-1-5-18") {
        throw "$label owner must be Administrators or SYSTEM (found $($acl.Owner)): $path"
    }
}

# The legacy folder is writable by standard users and this script runs as administrator:
# copy only the text files LightAPO uses and never follow a junction or symbolic link.
function Copy-LegacyItem($item, [string]$destination) {
    if (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
        Write-Output "Skipped link in legacy data: $($item.FullName)"
    } elseif ($item.PSIsContainer) {
        New-Item -ItemType Directory -Force -Path $destination | Out-Null
        foreach ($child in @(Get-ChildItem -LiteralPath $item.FullName -Force)) {
            Copy-LegacyItem $child (Join-Path $destination $child.Name)
        }
    } elseif (@(".txt", ".json") -contains $item.Extension) {
        Copy-Item -LiteralPath $item.FullName -Destination $destination -Force
    }
}

# Keep the transcript in an administrator-only Windows directory.
$LogDir = Join-Path $env:SystemRoot "Logs"
$logPath = Join-Path $LogDir "LightAPO-install.log"
Assert-AdminOwnedDirectory $LogDir "Windows Logs directory"
Start-Transcript -Path $logPath -Force | Out-Null
trap {
    Write-Output ("ERROR: " + ($_ | Out-String))
    try {
        if ((Get-Service -Name Audiosrv).Status -ne "Running") { Start-Service -Name Audiosrv }
    } catch {}
    try { Stop-Transcript -ErrorAction SilentlyContinue | Out-Null } catch {}
    exit 1
}

# ProgramData is writable by standard users; reject a pre-created link or foreign owner.
Assert-AdminOwnedDirectory $DataDir "LightAPO data directory"
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null
Assert-AdminOwnedDirectory $DataDir "LightAPO data directory"

$dllSource = Join-Path $SourceDir "build\LightAPO.dll"
$exeSource = Join-Path $SourceDir "build\LightAPO.exe"
if (-not (Test-Path $dllSource) -or -not (Test-Path $exeSource)) {
    throw "Build outputs not found. Run scripts\build.bat first."
}

$audioWasRunning = (Get-Service -Name Audiosrv).Status -eq "Running"
if ($audioWasRunning) { Stop-Service -Name Audiosrv -Force }
$running = @(Get-Process LightAPO,LightEQ -ErrorAction SilentlyContinue)
$running | Stop-Process -Force
# Stop-Process returns before the process ends and releases its files.
$running | ForEach-Object { [void]$_.WaitForExit(10000) }

if ((Test-Path -LiteralPath $LegacyDataDir) -and ($LegacyDataDir -ne $DataDir)) {
    $legacyTrusted = $true
    try {
        Assert-AdminOwnedDirectory $LegacyDataDir "LightEQ data directory"
    } catch {
        $legacyTrusted = $false
        Write-Output "Legacy data not migrated: $($_.Exception.Message)"
    }
    if ($legacyTrusted) {
        foreach ($item in @(Get-ChildItem -LiteralPath $LegacyDataDir -Force)) {
            $dst = Join-Path $DataDir $item.Name
            if (-not (Test-Path -LiteralPath $dst)) { Copy-LegacyItem $item $dst }
        }
    }
}

New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
# Retries because Windows or antivirus software can hold a file a moment longer.
function Copy-WithRetry([string]$source, [string]$destination) {
    for ($try = 1; ; $try++) {
        try {
            Copy-Item -LiteralPath $source -Destination $destination -Force
            return
        } catch [System.IO.IOException] {
            if ($try -ge 20) { throw }
            Start-Sleep -Milliseconds 250
        }
    }
}
Copy-WithRetry $dllSource (Join-Path $InstallDir "LightAPO.dll")
Copy-WithRetry $exeSource (Join-Path $InstallDir "LightAPO.exe")

Assert-AdminOwnedDirectory $DataDir "LightAPO data directory"
$configPath = Join-Path $DataDir "config.txt"
$profilesSource = Join-Path $SourceDir "resources\profiles"
$profilesDest = Join-Path $DataDir "profiles"
$meterPath = Join-Path $DataDir "meter.bin"
$flatPath = Join-Path $DataDir "flat.bin"
$backupPath = Join-Path $DataDir "backup.json"
foreach ($fixedPath in @($configPath, $profilesDest, $meterPath, $flatPath, $backupPath)) {
    Assert-NoReparsePoint $fixedPath "LightAPO data path"
}
if (-not (Test-Path $configPath)) {
    Copy-Item (Join-Path $SourceDir "resources\default_config.txt") $configPath -Force
}
New-Item -ItemType Directory -Force -Path $profilesDest | Out-Null
if (Test-Path $profilesSource) {
    Get-ChildItem $profilesSource -Filter "*.txt" | ForEach-Object {
        $dst = Join-Path $profilesDest $_.Name
        Assert-NoReparsePoint $dst "LightAPO profile file"
        if (-not (Test-Path $dst)) {
            Copy-Item $_.FullName $dst -Force
        }
    }
}
if (-not (Test-Path $meterPath)) {
    New-Item -ItemType File -Path $meterPath | Out-Null
}
# flat.bin and flat-<endpoint>.bin hold captured audio; clear stale copies on install/upgrade.
Get-ChildItem -LiteralPath $DataDir -Filter "flat-*.bin" -Force -ErrorAction SilentlyContinue |
    ForEach-Object { Assert-NoReparsePoint $_.FullName "LightAPO capture file" } |
    Out-Null
Get-ChildItem -LiteralPath $DataDir -Filter "flat-*.bin" -Force -ErrorAction SilentlyContinue |
    Remove-Item -Force -ErrorAction SilentlyContinue
if (Test-Path -LiteralPath $flatPath) {
    Remove-Item -LiteralPath $flatPath -Force -ErrorAction SilentlyContinue
}
New-Item -ItemType File -Path $flatPath -Force | Out-Null
& icacls $DataDir /grant "*S-1-5-32-545:(OI)(CI)M" | Out-Null
& icacls $DataDir /grant "*S-1-5-19:(OI)(CI)R" | Out-Null
& icacls $configPath /grant "*S-1-5-32-545:M" | Out-Null
& icacls $configPath /grant "*S-1-5-19:R" | Out-Null
& icacls $meterPath /grant "*S-1-5-32-545:M" | Out-Null
& icacls $meterPath /grant "*S-1-5-19:M" | Out-Null
& icacls $flatPath /grant "*S-1-5-32-545:M" | Out-Null
& icacls $flatPath /grant "*S-1-5-19:M" | Out-Null

$dll = Join-Path $InstallDir "LightAPO.dll"
$regsvr = Start-Process -FilePath "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList "/s `"$dll`"" -Wait -PassThru
if ($regsvr.ExitCode -ne 0) {
    throw "regsvr32 failed with exit code $($regsvr.ExitCode)."
}
$apoRegPath = "HKLM:\SOFTWARE\Classes\AudioEngine\AudioProcessingObjects\$ApoClsid"
if (-not (Test-Path $apoRegPath)) {
    throw "APO registration was not written to the registry."
}

$backup = @{}
if (Test-Path $backupPath) {
    Assert-NoReparsePoint $backupPath "LightAPO backup file"
    $raw = Get-Content $backupPath -Raw
    if ($raw) {
        $obj = $raw | ConvertFrom-Json
        foreach ($p in $obj.PSObject.Properties) {
            $backup[$p.Name] = $p.Value
        }
    }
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

function Restore-EndpointFromBackup([string]$guid, $entry) {
    if (-not (Test-GuidText $guid)) { return }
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
}

$renderRoot = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render"
$endpoints = @(Get-ChildItem $renderRoot | Where-Object {
    Test-Path (Join-Path $_.PSPath "FxProperties")
})
$changed = 0
$foundSelected = $false
foreach ($ep in $endpoints) {
    $guid = $ep.PSChildName
    $fxPath = Join-Path $ep.PSPath "FxProperties"
    $key = Get-Item $fxPath
    $names = $key.GetValueNames()
    $v5 = if ($names -contains $SfxName) { [string]$key.GetValue($SfxName) } else { $null }
    $v7 = if ($names -contains $EfxName) { [string]$key.GetValue($EfxName) } else { $null }
    if ($v5 -and $v5.StartsWith("!")) { $v5 = $null }
    if ($v7 -and $v7.StartsWith("!")) { $v7 = $null }

    $isEqualizer = ($v5 -ieq $EqPreClsid) -or ($v7 -ieq $EqPostClsid)
    $isOurs = ($v7 -ieq $ApoClsid)
    # Configure previously managed endpoints and any endpoint that is active now, so
    # re-running Setup after connecting new headphones/HDMI attaches the APO to them.
    $state = (Get-ItemProperty $ep.PSPath -ErrorAction SilentlyContinue).DeviceState
    $isActive = ($state -eq 1)

    if ($SelectedTargetGuid) {
        if ($guid -ieq $SelectedTargetGuid) {
            $foundSelected = $true
        } else {
            # Selected-output mode owns only the chosen endpoint: restore/detach
            # endpoints that an earlier all-devices install had configured.
            if ($isOurs) {
                if ($backup.ContainsKey($guid)) {
                    Restore-EndpointFromBackup $guid $backup[$guid]
                    $backup.Remove($guid)
                } else {
                    $fxSubKey = "SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render\$guid\FxProperties"
                    Remove-RegistryValue $fxSubKey $EfxName
                }
                Write-Output "Detached endpoint $guid (not in selected target)"
            }
            continue
        }
    } elseif (-not $isEqualizer -and -not $isOurs -and -not $isActive) {
        continue
    }

    $modesHad = $names -contains $EfxModesName
    $modes = @()
    $modesKind = $null
    if ($modesHad) {
        $modes = @($key.GetValue($EfxModesName))
        $modesKind = [string]$key.GetValueKind($EfxModesName)
    }

    if (-not $backup.ContainsKey($guid)) {
        # Never record our own values as the original ones (backup.json lost + reinstall).
        $entry = [ordered]@{
            value5 = $v5
            value7 = if ($isOurs) { $null } else { $v7 }
            disableSysFxHad = ($names -contains $DisableSysFxName)
            disableSysFx = if ($names -contains $DisableSysFxName) { $key.GetValue($DisableSysFxName) } else { $null }
            efxModesHad = ($modesHad -and -not $isOurs)
            efxModes = $modes
            efxModesKind = $modesKind
        }
        $backup[$guid] = $entry
    } elseif ($backup[$guid].PSObject.Properties.Name -notcontains "efxModesHad") {
        # Backup written by a version that did not set the EFX processing mode.
        $backup[$guid] | Add-Member -NotePropertyName efxModesHad -NotePropertyValue $modesHad
        $backup[$guid] | Add-Member -NotePropertyName efxModes -NotePropertyValue $modes
        $backup[$guid] | Add-Member -NotePropertyName efxModesKind -NotePropertyValue $modesKind
    }

    $child5 = $null
    if ($v5 -ieq $EqPreClsid) {
        $childKeyPath = "HKLM:\SOFTWARE\EqualizerAPO\Child APOs\$guid"
        if (Test-Path $childKeyPath) {
            $childKey = Get-Item $childKeyPath
            if ($childKey.GetValueNames() -contains $SfxName) {
                $child5 = [string]$childKey.GetValue($SfxName)
                if ($child5.StartsWith("!")) { $child5 = $null }
            }
        }
    } elseif ($v5) {
        $child5 = $v5
    }

    $fxSubKey = "SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render\$guid\FxProperties"
    if ($child5) {
        Set-RegistryValue $fxSubKey $SfxName $child5 ([Microsoft.Win32.RegistryValueKind]::String)
    } else {
        Remove-RegistryValue $fxSubKey $SfxName
    }
    Set-RegistryValue $fxSubKey $EfxName $ApoClsid ([Microsoft.Win32.RegistryValueKind]::String)
    # Windows only loads the EFX APO when it declares a streaming processing mode.
    # Keep any existing modes and add DEFAULT instead of replacing them.
    if ($modes -notcontains $DefaultMode) {
        $newModes = @()
        if ($modesHad) {
            $newModes = @($modes | Where-Object { $_ -and ([string]$_).Trim().Length -gt 0 } | ForEach-Object { [string]$_ })
        }
        if ($newModes -notcontains $DefaultMode) { $newModes += $DefaultMode }
        Set-RegistryValue $fxSubKey $EfxModesName ([string[]]$newModes) ([Microsoft.Win32.RegistryValueKind]::MultiString)
    }
    if ($names -contains $DisableSysFxName) {
        Set-RegistryValue $fxSubKey $DisableSysFxName 0 ([Microsoft.Win32.RegistryValueKind]::DWord)
    }
    $changed++
    Write-Output "Configured endpoint $guid"
}

if ($SelectedTargetGuid -and -not $foundSelected) {
    throw "Selected output device was not found."
}
if ($changed -eq 0) {
    Write-Output "No EqualizerAPO-enabled endpoints found; APO registered only."
}

New-Item -ItemType Directory -Force -Path "HKLM:\SOFTWARE\LightAPO" | Out-Null
$targetMode = if ($SelectedTargetGuid) { "selected" } else { "all" }
Set-RegistryValue "SOFTWARE\LightAPO" "InjectionTarget" $targetMode ([Microsoft.Win32.RegistryValueKind]::String)
Set-RegistryValue "SOFTWARE\LightAPO" "InjectionTargetGuid" $SelectedTargetGuid ([Microsoft.Win32.RegistryValueKind]::String)
Write-Output "Injection target: $targetMode $SelectedTargetGuid"

$json = $backup | ConvertTo-Json -Depth 5
Set-Content -Path $backupPath -Value $json -Encoding UTF8

$exePath = Join-Path $InstallDir "LightAPO.exe"
$shell = New-Object -ComObject WScript.Shell
function New-LightApoShortcut([string]$folder, [string]$label) {
    if (-not $folder) { return }
    $linkPath = Join-Path $folder "LightAPO.lnk"
    $sc = $shell.CreateShortcut($linkPath)
    $sc.TargetPath = $exePath
    $sc.WorkingDirectory = $InstallDir
    $sc.IconLocation = "$exePath,0"
    $sc.Description = "LightAPO"
    $sc.Save()
    Write-Output "$label shortcut: $linkPath"
}
if (-not $NoDesktop) {
    New-LightApoShortcut ([Environment]::GetFolderPath("Desktop")) "Desktop"
}
if (-not $NoStartMenu) {
    New-LightApoShortcut ([Environment]::GetFolderPath("Programs")) "Start menu"
}

Start-Service -Name Audiosrv
Write-Output "Installed. Audio service restarted. Backup: $backupPath"
Stop-Transcript | Out-Null
