#Requires -Version 5.1
<#
.SYNOPSIS
  Build the IOViewPro Setup with Inno Setup 6.3+ (7 supported) (ISCC.exe).

.DESCRIPTION
  Expects a windeployqt-processed folder (see tools/build-windows.ps1 output).
  Passes version/source/output to installer/IOViewPro.iss. Defaults match a
  standard Release build so zero-arg invocation works after building.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\package-inno.ps1
  powershell -ExecutionPolicy Bypass -File tools\package-inno.ps1 -Config Release -SourceDir .\build\windows-release\deploy
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug', 'RelWithDebInfo')]
    [string]$Config = 'Release',
    [string]$SourceDir = '',
    [string]$OutputDir = '',
    [string]$Version = '',
    [string]$IsccPath = ''
)

$ErrorActionPreference = 'Stop'
$RepoRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($SourceDir)) {
    $SourceDir = Join-Path $RepoRoot "build\windows-$($Config.ToLower())\deploy"
}
if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $RepoRoot "installer\Output"
}
if (-not (Test-Path -LiteralPath (Join-Path $SourceDir 'IOViewPro.exe'))) {
    throw "IOViewPro.exe not found in $SourceDir. Build first (tools/build-windows.ps1)."
}
# ISCC resolves relative paths in the .iss ([Files], OutputDir) against the
# script's own directory, not the CWD - pass absolute paths or the compile
# silently looks under installer\build\... and finds nothing.
$SourceDir = (Resolve-Path -LiteralPath $SourceDir).Path
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$OutputDir = (Resolve-Path -LiteralPath $OutputDir).Path
if ([string]::IsNullOrWhiteSpace($Version)) {
    $cmakeLists = Get-Content (Join-Path $RepoRoot 'CMakeLists.txt') -Raw
    $m = [regex]::Match($cmakeLists, 'project\s*\([^)]*\bVERSION\s+([0-9]+\.[0-9]+\.[0-9]+)')
    if (-not $m.Success) {
        throw 'No VERSION x.y.z found in CMakeLists.txt. Pass -Version explicitly.'
    }
    $Version = $m.Groups[1].Value
}
# Windows version resources need numeric-only fields; prerelease tags carry a
# suffix (2.0.0-rc.1) that belongs in AppVersion only.
$numericVersion = ($Version -split '-', 2)[0]
if ($numericVersion -notmatch '^\d+\.\d+\.\d+(\.\d+)?$') {
    throw "Version '$Version' does not yield a numeric x.y.z(.w) version."
}

$ISCC = $IsccPath
if ([string]::IsNullOrWhiteSpace($ISCC)) {
    $candidates = @(
        'C:\Program Files\Inno Setup 7\ISCC.exe',
        'C:\Program Files\Inno Setup 6\ISCC.exe',
        'C:\Program Files (x86)\Inno Setup 6\ISCC.exe'
    )
    $ISCC = $candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
if ([string]::IsNullOrWhiteSpace($ISCC) -or -not (Test-Path -LiteralPath $ISCC)) {
    throw 'ISCC.exe not found. Install Inno Setup (https://jrsoftware.org/isinfo.php) or pass -IsccPath.'
}
$iss = Join-Path $RepoRoot 'installer\IOViewPro.iss'

Write-Host "-- ISCC $Version (source: $SourceDir)"
& $ISCC "/DAppVersion=$Version" "/DAppVersionNumeric=$numericVersion" "/DSourceDir=$SourceDir" "/DOutputDir=$OutputDir" $iss
if ($LASTEXITCODE -ne 0) { throw "ISCC failed ($LASTEXITCODE)." }
Write-Host ''
Write-Host ("OK  setup: {0}" -f (Join-Path $OutputDir "IOViewPro-Setup-$Version-x64.exe"))
