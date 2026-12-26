param(
    [string]$BackupDir = "",
    [switch]$NoInstall
)

$ErrorActionPreference = "Stop"

$Root = Split-Path $PSScriptRoot -Parent
$VersionHeader = Get-Content (Join-Path $Root "src\common\app_version.h") -Raw
if ($VersionHeader -notmatch 'LIGHTAPO_VERSION_ANSI\s+"([^"]+)"') {
    throw "Could not read LIGHTAPO_VERSION_ANSI from app_version.h"
}
$Version = $Matches[1]
Write-Output "LightAPO ${Version}: build + package + local install"

Get-Process LightAPO, LightEQ -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 300

& cmd /c "`"$(Join-Path $Root 'scripts\build.bat')`""
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

& (Join-Path $Root "build\test_engine.exe")
if ($LASTEXITCODE -ne 0) { throw "test_engine failed" }

& (Join-Path $Root "build\test_com.exe")
if ($LASTEXITCODE -ne 0) { throw "test_com failed" }

$Stage = Join-Path $env:TEMP "LightAPO-release-$Version"
if (Test-Path $Stage) { Remove-Item $Stage -Recurse -Force }
foreach ($Dir in @("build", "scripts", "resources", "docs\screenshots", "src")) {
    New-Item -ItemType Directory -Force -Path (Join-Path $Stage $Dir) | Out-Null
}
Copy-Item (Join-Path $Root "build\LightAPO-Setup.exe") $Stage
Copy-Item (Join-Path $Root "build\LightAPO.exe"), (Join-Path $Root "build\LightAPO.dll") (Join-Path $Stage "build")
Copy-Item (Join-Path $Root "scripts\*") (Join-Path $Stage "scripts")
Copy-Item (Join-Path $Root "resources\*") (Join-Path $Stage "resources") -Recurse
Copy-Item (Join-Path $Root "docs\screenshots\*") (Join-Path $Stage "docs\screenshots")
Copy-Item (Join-Path $Root "src\*") (Join-Path $Stage "src") -Recurse
Copy-Item (Join-Path $Root "README.md"), (Join-Path $Root "LICENSE") $Stage

$OutDir = if ($BackupDir) { $BackupDir } else { Join-Path $Root "dist" }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$Zip = Join-Path $OutDir "LightAPO-v$Version-win64.zip"
if (Test-Path $Zip) { Remove-Item $Zip -Force }
Compress-Archive -Path (Join-Path $Stage "*") -DestinationPath $Zip
Copy-Item (Join-Path $Root "build\LightAPO-Setup.exe") (Join-Path $OutDir "LightAPO-Setup.exe") -Force
Remove-Item $Stage -Recurse -Force
$SetupOut = Join-Path $OutDir "LightAPO-Setup.exe"
$SetupHash = (Get-FileHash $SetupOut -Algorithm SHA256).Hash.ToLower()
$ZipHash = (Get-FileHash $Zip -Algorithm SHA256).Hash.ToLower()
Set-Content -Path "$SetupOut.sha256" -Value "$SetupHash  LightAPO-Setup.exe" -Encoding ASCII
Set-Content -Path "$Zip.sha256" -Value "$ZipHash  $(Split-Path $Zip -Leaf)" -Encoding ASCII
Write-Output "Package: $Zip"

if ($BackupDir) {
    $Backup = $BackupDir
    foreach ($Dir in @("build", "docs\screenshots", "scripts", "resources", "src")) {
        New-Item -ItemType Directory -Force -Path (Join-Path $Backup $Dir) | Out-Null
    }
    Copy-Item (Join-Path $Root "README.md"), (Join-Path $Root "LICENSE"), (Join-Path $Root ".gitignore") $Backup -Force
    Copy-Item (Join-Path $Root "build\LightAPO.exe"), (Join-Path $Root "build\LightAPO.dll"), (Join-Path $Root "build\LightAPO-Setup.exe") (Join-Path $Backup "build") -Force
    Copy-Item (Join-Path $Root "scripts\*") (Join-Path $Backup "scripts") -Force
    Copy-Item (Join-Path $Root "resources\*") (Join-Path $Backup "resources") -Recurse -Force
    Copy-Item (Join-Path $Root "docs\screenshots\*") (Join-Path $Backup "docs\screenshots") -Force
    Copy-Item (Join-Path $Root "src\*") (Join-Path $Backup "src") -Recurse -Force
    Write-Output "Backup updated: $Backup"
}

if (-not $NoInstall) {
    $LocalExe = Join-Path $Root "build\LightAPO.exe"
    $LocalHash = (Get-FileHash $LocalExe -Algorithm SHA256).Hash
    $InstalledExe = Join-Path $env:ProgramFiles "LightAPO\LightAPO.exe"
    $InstalledHash = if (Test-Path $InstalledExe) { (Get-FileHash $InstalledExe -Algorithm SHA256).Hash } else { "" }
    if ($InstalledHash -ne $LocalHash) {
        Write-Output "Installing LightAPO $Version locally (accept the UAC prompt)..."
        Start-Process -FilePath (Join-Path $Root "build\LightAPO-Setup.exe")
        $Installed = $false
        for ($i = 0; $i -lt 120; $i++) {
            Start-Sleep -Milliseconds 500
            if ((Test-Path $InstalledExe) -and ((Get-FileHash $InstalledExe -Algorithm SHA256).Hash -eq $LocalHash)) {
                $Installed = $true
                break
            }
        }
        if (-not $Installed) { throw "Local install not confirmed (UAC cancelled or setup failed)." }
        Start-Sleep -Milliseconds 1200
    }
    Write-Output "Local install matches build: LightAPO $Version"
}

Write-Output "DONE LightAPO $Version"
