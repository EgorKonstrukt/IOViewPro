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

$needsBuild = -not (Test-Path -LiteralPath $Exe)
if ($needsBuild) {
    Write-Host "-- Deploy copy missing, building first ..."
} else {
    $exeTime = (Get-Item -LiteralPath $Exe).LastWriteTime
    $inputs = @()
    foreach ($rel in @('src', 'tests', 'assets', 'third_party\lua')) {
        $dir = Join-Path $RepoRoot $rel
        if (Test-Path -LiteralPath $dir) {
            $inputs += @(Get-ChildItem -LiteralPath $dir -Recurse -File -ErrorAction SilentlyContinue)
        }
    }
    foreach ($rel in @('CMakeLists.txt', 'tests\CMakeLists.txt')) {
        $file = Join-Path $RepoRoot $rel
        if (Test-Path -LiteralPath $file) {
            $inputs += @(Get-Item -LiteralPath $file)
        }
    }
    $newer = @($inputs | Where-Object { $_.LastWriteTime -gt $exeTime } | Select-Object -First 1)
    if ($newer.Count -gt 0) {
        $needsBuild = $true
        Write-Host "-- Sources changed since the deploy copy ($($newer[0].Name)), rebuilding ..."
    }
}
if ($needsBuild) {
    & (Join-Path $PSScriptRoot 'build-windows.ps1') -Config $Config -BuildDir $BuildDir
}

if (-not (Test-Path -LiteralPath $Exe)) {
    throw "Still no runnable app at $Exe. Build failed - see output above."
}

Write-Host "-- Starting $Exe"
Start-Process -FilePath $Exe
