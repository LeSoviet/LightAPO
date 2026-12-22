# Runs the helper functions of uninstall.ps1 on a temporary folder. Uninstalls nothing.
$ErrorActionPreference = "Stop"
$script = Join-Path $PSScriptRoot "..\..\scripts\uninstall.ps1"
$errors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile($script, [ref]$null, [ref]$errors)
if ($errors) { throw "uninstall.ps1 does not parse: $($errors[0])" }
$ast.FindAll({ $args[0] -is [System.Management.Automation.Language.FunctionDefinitionAst] }, $false) |
    ForEach-Object { . ([scriptblock]::Create($_.Extent.Text)) }

$failed = 0
function Check([bool]$ok, [string]$name) {
    if (-not $ok) { $script:failed++ }
    Write-Output ("{0} {1}" -f $(if ($ok) { "PASS" } else { "FAIL" }), $name)
}

$root = Join-Path ([IO.Path]::GetTempPath()) ("LightAPO-test-" + [guid]::NewGuid())
$data = Join-Path $root "data"
$private = Join-Path $root "private"
New-Item -ItemType Directory -Force "$data\history\Rock", $private | Out-Null
Set-Content "$private\keep.txt" "x"
Set-Content "$data\history\Rock\one.txt" "x"
(Get-Item "$data\history\Rock\one.txt").IsReadOnly = $true
& cmd /c mklink /J "$data\profiles" "$private" | Out-Null
try {
    Remove-TreeWithRetry $data
    Check (-not (Test-Path $data)) "the data folder is removed, read-only files included"
    Check (Test-Path "$private\keep.txt") "files behind a link are not deleted"
    Remove-Tree (Join-Path $root "missing")
    Check $true "a missing folder is not an error"
    Check (Test-GuidText "{71D47AA9-D7AF-41F5-AE25-1C079DF0E33A}") "an identifier is accepted"
    Check (-not (Test-GuidText "..\..\Run")) "a path is not accepted as an identifier"
    Check (-not (Test-GuidText $null)) "an empty value is not accepted as an identifier"
} finally {
    if (Test-Path "$data\profiles") { & cmd /c rmdir "$data\profiles" | Out-Null }
    Remove-Item -LiteralPath $root -Recurse -Force
}
if ($failed) { exit 1 }
