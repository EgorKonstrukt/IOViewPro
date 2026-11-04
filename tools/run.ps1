#Requires -Version 5.1
<#
.SYNOPSIS
  Launch the runnable IOViewPro (the windeployqt-staged copy, not the raw build output).

.DESCRIPTION
  A common mistake is double-clicking build\windows-release\IOViewPro.exe, which
  fails with "Qt6Network.dll was not found": Qt DLLs live next to the *deployed*
  copy only. This script resolves <BuildDir>\deploy\IOViewPro.exe (building +
  deploying first when stale or missing) and starts it.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\run.ps1
  powershell -ExecutionPolicy Bypass -File tools\run.ps1 -Config Release
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug', 'RelWithDebInfo')]
    [string]$Config = 'Release',
    [string]$BuildDir = ''
)

$ErrorActionPreference = 'Stop'
$RepoRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $RepoRoot "build\windows-$($Config.ToLower())"
}
$Exe = Join-Path $BuildDir 'deploy\IOViewPro.exe'

if (-not (Test-Path -LiteralPath $Exe)) {
    Write-Host "-- Deploy copy missing, building first ..."
    & (Join-Path $PSScriptRoot 'build-windows.ps1') -Config $Config
}

if (-not (Test-Path -LiteralPath $Exe)) {
    throw "Still no runnable app at $Exe. Build failed — see output above."
}

Write-Host "-- Starting $Exe"
Start-Process -FilePath $Exe
