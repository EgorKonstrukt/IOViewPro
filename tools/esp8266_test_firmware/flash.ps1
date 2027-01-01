#Requires -Version 5.1
<#
.SYNOPSIS
    Build and optionally flash the IOViewPro ESP8266 test firmware.

.DESCRIPTION
    Builds tools\esp8266_test_firmware\esp8266_test_firmware.ino with the
    Arduino IDE 1.8.x console launcher (arduino_debug.exe) into
    build\esp8266_test_firmware under the repo root, then flashes the
    produced .ino.bin at offset 0x0 with esptool.

.PARAMETER Port
    Serial port of the ESP8266 board (default COM26).

.PARAMETER Baud
    Flashing baud rate (default 115200).

.PARAMETER Board
    Arduino FQBN (default esp8266:esp8266:nodemcuv2).

.PARAMETER BuildOnly
    Build only, do not flash.

.PARAMETER ArduinoDebug
    Explicit path to arduino_debug.exe (default: auto-detect).

.PARAMETER Esptool
    Explicit path to esptool.exe (default: auto-detect).

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\esp8266_test_firmware\flash.ps1 -BuildOnly

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\esp8266_test_firmware\flash.ps1 -Port COM26
#>
[CmdletBinding()]
param(
    [string]$Port = 'COM26',
    [int]$Baud = 115200,
    [string]$Board = 'esp8266:esp8266:nodemcuv2',
    [switch]$BuildOnly,
    [string]$ArduinoDebug = '',
    [string]$Esptool = ''
)

$ErrorActionPreference = 'Stop'

$scriptDir = $PSScriptRoot
if ([string]::IsNullOrEmpty($scriptDir)) {
    $scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
}
$toolsDir = Split-Path -Parent $scriptDir
$repoRoot = Split-Path -Parent $toolsDir
$sketch = Join-Path $scriptDir 'esp8266_test_firmware.ino'
$buildDir = Join-Path (Join-Path $repoRoot 'build') 'esp8266_test_firmware'

if (-not (Test-Path -LiteralPath $sketch)) {
    throw "Sketch not found: $sketch"
}

# --- locate arduino_debug.exe -------------------------------------------
if ([string]::IsNullOrEmpty($ArduinoDebug)) {
    $arduinoCandidates = @(
        'C:\Program Files (x86)\Arduino\arduino_debug.exe',
        'C:\Program Files\Arduino\arduino_debug.exe'
    )
    foreach ($candidate in $arduinoCandidates) {
        if (Test-Path -LiteralPath $candidate) {
            $ArduinoDebug = $candidate
            break
        }
    }
}
if ([string]::IsNullOrEmpty($ArduinoDebug)) {
    throw 'arduino_debug.exe not found. Install Arduino IDE 1.8.x or pass -ArduinoDebug <path>.'
}
if (-not (Test-Path -LiteralPath $ArduinoDebug)) {
    throw "arduino_debug.exe not found at: $ArduinoDebug"
}

# --- build --------------------------------------------------------------
if (-not (Test-Path -LiteralPath $buildDir)) {
    New-Item -ItemType Directory -Path $buildDir -Force | Out-Null
}

$esp8266IndexUrl = 'https://arduino.esp8266.com/stable/package_esp8266com_index.json'
Write-Host "[build] arduino_debug : $ArduinoDebug"
Write-Host "[build] board         : $Board"
Write-Host "[build] sketch        : $sketch"
Write-Host "[build] build path    : $buildDir"
Write-Host "[build] esp8266 index : $esp8266IndexUrl"
& $ArduinoDebug --verify --board $Board --pref "build.path=$buildDir" --pref "boardsmanager.additional.urls=$esp8266IndexUrl" $sketch
if ($LASTEXITCODE -ne 0) {
    throw "arduino_debug build failed with exit code $LASTEXITCODE."
}
Write-Host '[build] ok'

# --- locate produced binary ---------------------------------------------
$bin = Join-Path $buildDir 'esp8266_test_firmware.ino.bin'
if (-not (Test-Path -LiteralPath $bin)) {
    throw "Expected firmware binary not found: $bin"
}

if ($BuildOnly) {
    Write-Host '[flash] skipped (-BuildOnly)'
    Write-Host "[done] firmware: $bin"
    exit 0
}

# --- locate esptool -----------------------------------------------------
if ([string]::IsNullOrEmpty($Esptool)) {
    $esptoolCmd = Get-Command 'esptool.exe' -ErrorAction SilentlyContinue
    if ($null -ne $esptoolCmd) {
        $Esptool = $esptoolCmd.Source
    }
}
if ([string]::IsNullOrEmpty($Esptool)) {
    $pyRoot = Join-Path $env:LOCALAPPDATA 'Programs\Python'
    if (Test-Path -LiteralPath $pyRoot) {
        $candidate = Get-ChildItem -LiteralPath $pyRoot -Directory -Filter 'Python3*' -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending |
            ForEach-Object { Join-Path $_.FullName 'Scripts\esptool.exe' } |
            Where-Object { Test-Path -LiteralPath $_ } |
            Select-Object -First 1
        if ($null -ne $candidate) {
            $Esptool = $candidate
        }
    }
}
if ([string]::IsNullOrEmpty($Esptool)) {
    throw 'esptool.exe not found. Install esptool or pass -Esptool <path>.'
}
if (-not (Test-Path -LiteralPath $Esptool)) {
    throw "esptool.exe not found at: $Esptool"
}

# --- flash --------------------------------------------------------------
Write-Host "[flash] esptool       : $Esptool"
Write-Host "[flash] port          : $Port at $Baud baud"
Write-Host "[flash] image         : $bin"
& $Esptool --chip esp8266 --port $Port --baud $Baud --before default_reset --after hard_reset write_flash 0x0 $bin
if ($LASTEXITCODE -ne 0) {
    throw "esptool failed with exit code $LASTEXITCODE."
}
Write-Host "[done] flashed $bin to $Port"
