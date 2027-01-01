#Requires -Version 5.1
<#
.SYNOPSIS
  Deslop mechanical audit for IOViewPro (docs/DESLOP.md S3 Phase 6, S6.1).
  Read-only: reports oversized files, dead-API candidates, duplicated
  4-line blocks, TODOs. Exits 1 if any oversized file or TODO is found,
  so CI can use it as a gate once the baseline is clean.
#>
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
$srcFiles = Get-ChildItem -Recurse -File "$root\src" -Include *.cpp, *.h
$fail = $false

Write-Host "== Pure LOC > 250 (docs/DESLOP.md S8) =="
foreach ($f in $srcFiles) {
    $pure = (Get-Content $f.FullName | Where-Object { $_.Trim() -ne '' -and -not $_.TrimStart().StartsWith('//') }).Count
    if ($pure -gt 250) { Write-Host ("  {0,4}  {1}" -f $pure, $f.FullName.Substring($root.Length + 1)); $fail = $true }
}

Write-Host "== Dead public API candidates (decl+def only, no callers) =="
$allText = @{}
foreach ($f in ($srcFiles + (Get-ChildItem -Recurse -File "$root\tests" -Include *.cpp, *.h))) {
    $allText[$f.FullName] = Get-Content $f.FullName -Raw
}
foreach ($h in $srcFiles | Where-Object Extension -eq '.h') {
    foreach ($line in (Get-Content $h.FullName)) {
        if ($line -notmatch '\{' -and $line -match '^\s+(?:static\s+|virtual\s+|explicit\s+|inline\s+)*[\w:<>,\*& ]+?\b(\w+)\s*\([^;]*\)\s*(const)?\s*;' -and $Matches[1] -notin @('if','for','while')) {
            $name = $Matches[1]
            # calls outside this header, minus own definition line(s) in .cpp
            # (a definition starts in column 0: "RetType Class::name(...)" ;
            #  indented "Class::name(...)" is a call site, not a definition)
            $calls = 0
            foreach ($k in $allText.Keys) {
                if ($k -eq $h.FullName) { continue }
                foreach ($l in ($allText[$k] -split "`n")) {
                    $calls += ([regex]::Matches($l, [regex]::Escape($name))).Count
                    if ($k -like '*.cpp' -and $l -match ('^\S.*::' + [regex]::Escape($name) + '\s*\(')) { $calls -= 1 }
                }
            }
            if ($calls -le 0) {
                Write-Host ("  candidate: {0}::{1}" -f ($h.FullName.Substring($root.Length + 1)), $name)
            }
        }
    }
}

Write-Host "== Duplicated 4-line blocks in src/*.cpp (top 15) =="
$blocks = @{}
foreach ($f in $srcFiles | Where-Object Extension -eq '.cpp') {
    $lines = (Get-Content $f.FullName | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' -and -not $_.StartsWith('//') })
    for ($i = 0; $i -le $lines.Count - 4; $i++) {
        if ($lines[$i] -in @('{', '}')) { continue }
        $key = ($lines[$i..($i + 3)] -join "`n")
        if (-not $blocks.ContainsKey($key)) { $blocks[$key] = @() }
        $blocks[$key] += "$($f.Name):$($i + 1)"
    }
}
$blocks.GetEnumerator() | Where-Object { $_.Value.Count -gt 1 } | Sort-Object { $_.Value.Count } -Descending | Select-Object -First 15 | ForEach-Object {
    Write-Host ("  x{0} {1} :: {2}" -f $_.Value.Count, ($_.Value -join ', '), $_.Key.Split("`n")[0])
}

Write-Host "== TODO/FIXME in src+tests =="
$todos = Get-ChildItem -Path "$root\src", "$root\tests" -Recurse -File -Include *.cpp, *.h -ErrorAction SilentlyContinue |
    Select-String -Pattern '\bTODO\b|\bFIXME\b'
foreach ($t in $todos) { Write-Host ("  {0}:{1}: {2}" -f $t.Path.Substring($root.Length + 1), $t.LineNumber, $t.Line.Trim()) }
if ($todos) { $fail = $true }

if ($fail) { Write-Host "deslop-check: FINDINGS (see above)"; exit 1 }
Write-Host "deslop-check: clean"
