#Requires -Version 5.1
<#
.SYNOPSIS
  Fetch authoritative button icons from oclero/qlementine-icons (MIT).

.DESCRIPTION
  Clones https://github.com/oclero/qlementine-icons into third_party/ and
  copies the SVGs matching IOViewPro logical names into assets/icons/,
  overwriting the offline fallback set. The UI works without this step;
  run it for pixel-perfect upstream artwork or after upstream updates.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\fetch-icons.ps1
#>
[CmdletBinding()]
param(
    [string]$UpstreamUrl = 'https://github.com/oclero/qlementine-icons.git',
    [string]$Branch = 'master'
)

$ErrorActionPreference = 'Stop'
$RepoRoot  = Split-Path -Parent $PSScriptRoot
$ThirdParty = Join-Path $RepoRoot 'third_party\qlementine-icons'
$IconsDir   = Join-Path $RepoRoot 'assets\icons'

# Logical name -> upstream filename hints (first hit wins after sorting by
# name length, so exact/short names like "pause.svg" beat "pause-music.svg").
# Mappings marked (*) are closest-concept substitutes: upstream ships no
# dedicated glyph for them.
$IconMap = [ordered]@{
    'connect'     = @('*connect*.svg', '*link*.svg', '*plug*.svg')        # (*) link.svg = connected
    'disconnect'  = @('*disconnect*.svg', '*unlink*.svg', '*link-break*.svg') # (*) link-break.svg = unlinked
    'serial'      = @('*serial*.svg', '*uart*.svg', '*terminal*.svg', '*console*.svg', 'cpu.svg') # (*) MCU chip
    'refresh'     = @('*refresh*.svg', '*reload*.svg', '*update*.svg')
    'clear'       = @('*clear*.svg', '*eraser*.svg')
    'trash'       = @('*trash*.svg', '*delete*.svg')
    'save'        = @('*save*.svg', '*floppy*.svg')
    'search'      = @('*search*.svg', '*find*.svg', '*magnifier*.svg')
    'filter'      = @('*filter*.svg', '*funnel*.svg')
    'send'        = @('*send*.svg', '*paper-plane*.svg')
    'pause'       = @('*pause*.svg')
    'play'        = @('*play*.svg')
    'stop'        = @('*stop*.svg')
    'settings'    = @('*settings*.svg', '*gear*.svg', '*cog*.svg')
    'info'        = @('*info*.svg')
    'usb'         = @('*usb*.svg')
    'folder-open' = @('*folder-open*.svg')
    'calculator'  = @('*calculator*.svg')
}

function Find-UpstreamIcon([string[]]$Patterns) {
    $seen = @{}
    $hits = @()
    foreach ($pat in $Patterns) {
        Get-ChildItem -LiteralPath $ThirdParty -Filter '*.svg' -Recurse -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -like $pat -and -not $seen.ContainsKey($_.FullName) } |
            ForEach-Object { $seen[$_.FullName] = $true; $hits += $_ }
    }
    if ($hits.Count -eq 0) { return $null }
    # Shortest filename first (exact names win); alphabetical tiebreak keeps
    # "filter.svg" ahead of "funnel.svg".
    return ($hits | Sort-Object { $_.Name.Length }, { $_.Name } | Select-Object -First 1).FullName
}

# --- clone / update -----------------------------------------------------------
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw 'git is required (https://git-scm.com/downloads).'
}
if (Test-Path (Join-Path $ThirdParty '.git')) {
    Write-Host '-- Updating existing third_party/qlementine-icons ...'
    git -C $ThirdParty fetch --depth 1 origin $Branch
    git -C $ThirdParty checkout $Branch
    git -C $ThirdParty reset --hard "origin/$Branch"
} else {
    Write-Host '-- Cloning qlementine-icons (shallow) ...'
    New-Item -ItemType Directory -Path (Split-Path $ThirdParty) -Force | Out-Null
    git clone --depth 1 --branch $Branch $UpstreamUrl $ThirdParty
}

# --- copy ---------------------------------------------------------------------
if (-not (Test-Path -LiteralPath $IconsDir)) {
    throw "Icons dir not found: $IconsDir"
}
$ok = 0; $missed = @()
foreach ($logical in $IconMap.Keys) {
    $src = Find-UpstreamIcon $IconMap[$logical]
    $dst = Join-Path $IconsDir "$logical.svg"
    if ($src) {
        Copy-Item -LiteralPath $src -Destination $dst -Force
        Write-Host ("ok  {0,-12} <- {1}" -f $logical, [IO.Path]::GetFileName($src))
        $ok++
    } else {
        Write-Warning ("miss {0}: no upstream match, keeping fallback" -f $logical)
        $missed += $logical
    }
}
Write-Host ("-- {0}/{1} icons refreshed from upstream." -f $ok, $IconMap.Count)
if ($missed.Count -gt 0) {
    Write-Host ("   Missing: {0} (fallbacks retained, UI unaffected)" -f ($missed -join ', '))
}
Write-Host 'Upstream license: MIT (oclero/qlementine-icons). Attribution in assets/icons/README.md.'
