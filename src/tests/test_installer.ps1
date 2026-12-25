# Runs the helper functions of install.ps1 on a temporary folder. Installs nothing.
$ErrorActionPreference = "Stop"
$script = Join-Path $PSScriptRoot "..\..\scripts\install.ps1"
$errors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile($script, [ref]$null, [ref]$errors)
if ($errors) { throw "install.ps1 does not parse: $($errors[0])" }
$ast.FindAll({ $args[0] -is [System.Management.Automation.Language.FunctionDefinitionAst] }, $false) |
    ForEach-Object { . ([scriptblock]::Create($_.Extent.Text)) }

$failed = 0
function Check([bool]$ok, [string]$name) {
    if (-not $ok) { $script:failed++ }
    Write-Output ("{0} {1}" -f $(if ($ok) { "PASS" } else { "FAIL" }), $name)
}

$root = Join-Path ([IO.Path]::GetTempPath()) ("LightAPO-test-" + [guid]::NewGuid())
$legacy = Join-Path $root "legacy"
$data = Join-Path $root "data"
$private = Join-Path $root "private"
New-Item -ItemType Directory -Force "$legacy\history\Rock", $data, $private | Out-Null
Set-Content "$private\secret.txt" "x"
Set-Content "$legacy\config.txt" "enabled=1"
Set-Content "$legacy\history\Rock\one.txt" "enabled=1"
Set-Content "$legacy\tool.exe" "x"
& cmd /c mklink /J "$legacy\profiles" "$private" | Out-Null
& cmd /c mklink /J "$legacy\history\Jazz" "$private" | Out-Null
try {
    foreach ($item in @(Get-ChildItem -LiteralPath $legacy -Force)) {
        Copy-LegacyItem $item (Join-Path $data $item.Name) | Out-Null
    }
    Check (Test-Path "$data\config.txt") "legacy config is migrated"
    Check (Test-Path "$data\history\Rock\one.txt") "legacy history is migrated"
    Check (-not (Test-Path "$data\profiles")) "a link at the top level is not followed"
    Check (-not (Test-Path "$data\history\Jazz")) "a nested link is not followed"
    Check (-not (Test-Path "$data\tool.exe")) "other file types are not copied"

    $refused = $false
    try { Assert-AdminOwnedDirectory "$legacy\profiles" "test" } catch { $refused = $true }
    Check $refused "a link is refused as a data directory"
    Check (Test-GuidText "{72D75DD8-0525-4776-9C46-BE8567140FF2}") "valid output endpoint guid is accepted"
    Check (-not (Test-GuidText "not-a-guid")) "invalid output endpoint guid is rejected"
    Check (-not (Test-GuidText "{72D75DD8-0525-4776-9C46-BE8567140FF2};calc")) "trailing text in endpoint guid is rejected"
} finally {
    & cmd /c rmdir "$legacy\profiles" | Out-Null
    & cmd /c rmdir "$legacy\history\Jazz" | Out-Null
    Remove-Item -LiteralPath $root -Recurse -Force
}
if ($failed) { exit 1 }
