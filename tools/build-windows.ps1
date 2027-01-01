#Requires -Version 5.1
<#
.SYNOPSIS
  Configure + build IOViewPro on Windows (MSVC + stock Qt 6, no QtSerialPort needed).

.DESCRIPTION
  Auto-detects Qt (C:\Qt\<ver>\msvc2022_64), activates the MSVC environment via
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
if ([string]::IsNullOrWhiteSpace($QtPrefix) -and $env:QT_ROOT_DIR) {
    $QtPrefix = $env:QT_ROOT_DIR
}
if ([string]::IsNullOrWhiteSpace($QtPrefix)) {
    # Directory names sort lexicographically ("6.10" < "6.9"), so order by the
    # parsed version to let a newer Qt win.
    $qtDirs = @(Get-ChildItem 'C:\Qt' -Directory -ErrorAction SilentlyContinue |
        ForEach-Object {
            $ver = [version]'0.0'
            if ([version]::TryParse($_.Name, [ref]$ver)) {
                [pscustomobject]@{ Version = $ver; Root = $_.FullName }
            }
        } | Sort-Object Version -Descending)
    $candidates = @($qtDirs | ForEach-Object {
            $p = Join-Path $_.Root 'msvc2022_64'
            if (Test-Path (Join-Path $p 'bin\windeployqt.exe')) { return $p }
        } | Where-Object { $_ })
    if ($candidates.Count -eq 0) {
        throw 'Qt msvc2022_64 not found under C:\Qt. Pass -QtPrefix explicitly.'
    }
    $QtPrefix = $candidates[0]
}
$QtBin = Join-Path $QtPrefix 'bin'
if (-not (Test-Path (Join-Path $QtBin 'windeployqt.exe'))) {
    throw "windeployqt.exe not found in $QtBin"
}
# Tests and the built exe need the Qt runtime on PATH in this session.
$env:PATH = "$QtBin;$env:PATH"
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
if (-not $VsDevCmd) { throw 'VsDevCmd.bat not found - install MSVC 2022 (Build Tools suffice).' }
Write-Host "-- MSVC: $VsDevCmd"

# --- configure -----------------------------------------------------------------
New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null
# A CMake cache written by another machine/VS install can point at a compiler
# that no longer exists or belongs to another VS; clear it so configure picks
# the current toolchain.
$cacheFile = Join-Path $BuildDir 'CMakeCache.txt'
if (Test-Path -LiteralPath $cacheFile) {
    $staleCompiler = $null
    $vsRoot = Split-Path (Split-Path (Split-Path $VsDevCmd -Parent) -Parent) -Parent
    foreach ($key in @('CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER')) {
        $m = Select-String -LiteralPath $cacheFile -Pattern ('^' + $key + ':[^=]+=(.+)$') | Select-Object -First 1
        if ($m) {
            $compiler = $m.Matches[0].Groups[1].Value.Trim()
            if ($compiler) {
                $compilerNorm = $compiler.Replace('/', '\')
                if (-not (Test-Path -LiteralPath $compiler) -or -not $compilerNorm.StartsWith($vsRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
                    $staleCompiler = $compiler
                    break
                }
            }
        }
    }
    if ($staleCompiler) {
        Write-Host "-- Stale CMake cache (compiler $staleCompiler does not match current VS); clearing ..."
        $cmakeFiles = Join-Path $BuildDir 'CMakeFiles'
        if (Test-Path -LiteralPath $cmakeFiles) { Remove-Item -LiteralPath $cmakeFiles -Recurse -Force }
        Remove-Item -LiteralPath $cacheFile -Force
    }
}
$cmakeArgs = @(
    '-S', ('"' + $RepoRoot + '"'),
    '-B', ('"' + $BuildDir + '"'),
    '-G', '"NMake Makefiles"',
    "-DCMAKE_BUILD_TYPE=$Config",
    ('-DCMAKE_PREFIX_PATH="' + $QtPrefix + '"')
)
if ($SkipTests) { $cmakeArgs += '-DIOVIEW_ENABLE_TESTS=OFF' }

$cfg = '"' + $VsDevCmd + '" -arch=amd64 >nul && cmake ' + ($cmakeArgs -join ' ')
Write-Host "-- Configuring: $cfg"
cmd /c $cfg
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed ($LASTEXITCODE)." }

# --- build ----------------------------------------------------------------------
$build = '"' + $VsDevCmd + '" -arch=amd64 >nul && cmake --build "' + $BuildDir + '" --config ' + $Config
Write-Host '-- Building ...'
cmd /c $build
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)." }

# --- tests -----------------------------------------------------------------------
if (-not $SkipTests) {
    Write-Host '-- Running tests ...'
    $ctestCmd = '"' + $VsDevCmd + '" -arch=amd64 >nul && ctest --test-dir "' + $BuildDir + '" --output-on-failure -C ' + $Config
    cmd /c $ctestCmd
    if ($LASTEXITCODE -ne 0) { throw "tests failed ($LASTEXITCODE)." }
}

# --- install + windeployqt --------------------------------------------------------
if (-not $SkipDeploy) {
    Write-Host "-- Installing to $DeployDir ..."
    $installCmd = '"' + $VsDevCmd + '" -arch=amd64 >nul && cmake --install "' + $BuildDir + '" --prefix "' + $DeployDir + '" --config ' + $Config
    cmd /c $installCmd
    if ($LASTEXITCODE -ne 0) { throw "install failed ($LASTEXITCODE)." }
    Write-Host '-- windeployqt ...'
    # A Debug build links Qt debug DLLs; deploying the release ones there would
    # mismatch the CRT.
    $deployMode = '--release'
    if ($Config -eq 'Debug') { $deployMode = '--debug' }
    & (Join-Path $QtBin 'windeployqt.exe') $deployMode --no-translations --no-system-d3d-compiler `
        --no-opengl-sw --compiler-runtime (Join-Path $DeployDir 'IOViewPro.exe')
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)." }
    Write-Host ''
    Write-Host ("OK  runnable app: {0}" -f (Join-Path $DeployDir 'IOViewPro.exe'))
    Write-Host ('    installer input: powershell -ExecutionPolicy Bypass -File tools\package-inno.ps1 -SourceDir "' + $DeployDir + '"')
}
