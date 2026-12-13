#Requires -Version 5.1
<#
.SYNOPSIS
  Configure + build IOViewPro on Windows (MSVC + stock Qt 6, no QtSerialPort needed).

.DESCRIPTION
  Auto-detects Qt ($env:QT_ROOT_DIR, else newest C:\Qt\<ver>\<arch>), activates the MSVC environment via
  VsDevCmd, configures with NMake Makefiles, builds, runs tests, installs to
  <BuildDir>\deploy and runs windeployqt so the folder is runnable/portable.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\build-windows.ps1 -Config Release
  powershell -ExecutionPolicy Bypass -File tools\build-windows.ps1 -Config Debug -SkipTests
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug', 'RelWithDebInfo')]
    [string]$Config = 'Release',
    [string]$QtPrefix = '',
    [string]$BuildDir = '',
    [switch]$SkipTests,
    [switch]$SkipDeploy
)

$ErrorActionPreference = 'Stop'
$RepoRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $RepoRoot "build\windows-$($Config.ToLower())"
}
$DeployDir = Join-Path $BuildDir 'deploy'

# --- Qt auto-detect ------------------------------------------------------------
if ([string]::IsNullOrWhiteSpace($QtPrefix)) {
    # CI (jurplel/install-qt-action) exports QT_ROOT_DIR pointing at its
    # install tree, whose arch subdir is named win64_msvc2022_64 -- not the
    # official-installer layout under C:\Qt. Honor the env first.
    if (-not [string]::IsNullOrWhiteSpace($env:QT_ROOT_DIR) -and
        (Test-Path (Join-Path $env:QT_ROOT_DIR 'bin\qmake.exe'))) {
        $QtPrefix = $env:QT_ROOT_DIR
    }
    else {
        # Local installs: any C:\Qt\<version>\<arch> dir holding qmake.exe,
        # newest version first (numeric sort: 6.10 must beat 6.9).
        $withDeploy = @()
        $qmakeOnly = @()
        $verDirs = Get-ChildItem 'C:\Qt' -Directory -ErrorAction SilentlyContinue |
            Sort-Object @{ Expression = { try { [version]$_.Name } catch { [version]'0.0.0' } } } -Descending
        foreach ($verDir in $verDirs) {
            $archDirs = @(Get-ChildItem $verDir.FullName -Directory -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending)
            foreach ($archDir in ($archDirs + $verDir)) {
                if (Test-Path (Join-Path $archDir.FullName 'bin\qmake.exe')) {
                    if (Test-Path (Join-Path $archDir.FullName 'bin\windeployqt.exe')) {
                        $withDeploy += $archDir.FullName
                    }
                    else {
                        $qmakeOnly += $archDir.FullName
                    }
                }
            }
        }
        $candidates = @($withDeploy + $qmakeOnly)
        if ($candidates.Count -eq 0) {
            throw 'No Qt install with bin\qmake.exe found under C:\Qt (and QT_ROOT_DIR unset). Pass -QtPrefix explicitly.'
        }
        $QtPrefix = $candidates[0]
    }
}
$QtBin = Join-Path $QtPrefix 'bin'
if (-not (Test-Path (Join-Path $QtBin 'windeployqt.exe'))) {
    throw "windeployqt.exe not found in $QtBin"
}
Write-Host "-- Qt: $QtPrefix"

# --- MSVC environment ----------------------------------------------------------
function Find-VsDevCmd {
    $roots = @(
        'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat',
        'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat',
        'C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\Common7\Tools\VsDevCmd.bat'
    )
    foreach ($r in $roots) { if (Test-Path -LiteralPath $r) { return $r } }
    $found = Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio*' -Filter 'VsDevCmd.bat' -Recurse -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($found) { return $found.FullName }
    return $null
}
$VsDevCmd = Find-VsDevCmd
if (-not $VsDevCmd) { throw 'VsDevCmd.bat not found — install MSVC 2022 (Build Tools suffice).' }
Write-Host "-- MSVC: $VsDevCmd"

# --- configure -----------------------------------------------------------------
New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null
$cmakeArgs = @(
    '-S', "`"$RepoRoot`"",
    '-B', "`"$BuildDir`"",
    '-G "NMake Makefiles"',
    "-DCMAKE_BUILD_TYPE=$Config",
    "-DCMAKE_PREFIX_PATH=`"$QtPrefix`""
)
if ($SkipTests) { $cmakeArgs += '-DIOVIEW_ENABLE_TESTS=OFF' }

$cfg = "`"$VsDevCmd`" -arch=amd64 >nul && cmake $($cmakeArgs -join ' ')"
Write-Host "-- Configuring: $cfg"
cmd /c $cfg
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed ($LASTEXITCODE)." }

# --- build ----------------------------------------------------------------------
$build = "`"$VsDevCmd`" -arch=amd64 >nul && cmake --build `"$BuildDir`" --config $Config"
Write-Host '-- Building ...'
cmd /c $build
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)." }

# --- tests -----------------------------------------------------------------------
if (-not $SkipTests) {
    Write-Host '-- Running tests ...'
    cmd /c "`"$VsDevCmd`" -arch=amd64 >nul && ctest --test-dir `"$BuildDir`" --output-on-failure -C $Config"
    if ($LASTEXITCODE -ne 0) { throw "tests failed ($LASTEXITCODE)." }
}

# --- install + windeployqt --------------------------------------------------------
if (-not $SkipDeploy) {
    Write-Host "-- Installing to $DeployDir ..."
    cmd /c "`"$VsDevCmd`" -arch=amd64 >nul && cmake --install `"$BuildDir`" --prefix `"$DeployDir`" --config $Config"
    if ($LASTEXITCODE -ne 0) { throw "install failed ($LASTEXITCODE)." }
    Write-Host '-- windeployqt ...'
    & (Join-Path $QtBin 'windeployqt.exe') --release --no-translations --no-system-d3d-compiler `
        --no-opengl-sw --compiler-runtime (Join-Path $DeployDir 'IOViewPro.exe')
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)." }
    Write-Host ''
    Write-Host ("OK  runnable app: {0}" -f (Join-Path $DeployDir 'IOViewPro.exe'))
    Write-Host ("    installer input: powershell -ExecutionPolicy Bypass -File tools\package-inno.ps1 -SourceDir `"$DeployDir`"")
}
