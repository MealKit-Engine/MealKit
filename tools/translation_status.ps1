# What the translations lack: every language file compared with the complete one beside it (ko.txt, editor.ko.txt, and en.txt for
# game text), in the engine, its samples and the suite repositories checked out beside it.
#   pwsh -NoProfile -File tools/translation_status.ps1             one line per folder and language that is behind
#   pwsh -NoProfile -File tools/translation_status.ps1 -List ja    the lines themselves, to translate
# missing: a text without a line (shown in English). unused: a line whose English text is gone or has changed.
# The manual's pages have their own report: MealKit-Docs tools/build.py status. Only Korean has to be complete (check_strings.ps1).
param([string]$List = "")
$ErrorActionPreference = "Stop"
$engine = Split-Path -Parent $PSScriptRoot

function Get-Keys([string]$file, [bool]$game) {
    $keys = New-Object System.Collections.Hashtable ([StringComparer]::Ordinal)
    foreach ($line in [IO.File]::ReadAllLines($file)) {
        if ($line -eq "" -or $line.StartsWith("#") -or $line.StartsWith("@")) { continue }
        if ($game) { if ($line -match '^\s*([A-Za-z0-9_.-]+)\s*=') { $keys[$Matches[1]] = $line } }
        else {
            $eq = $line.IndexOf(" = ")
            if ($eq -ge 0) { $keys[$line.Substring(0, $eq)] = $line }
        }
    }
    return , $keys
}

$folders = @("$engine/engine/res/strings")
$folders += Get-ChildItem "$engine/templates/*/assets/strings", "$engine/samples/*/assets/strings" -Directory -ErrorAction SilentlyContinue | ForEach-Object FullName
foreach ($repo in "MkKit", "MkRender", "MkUI", "MkFx", "MkAudio", "MkQA", "MkManager") {
    $dir = Join-Path (Split-Path -Parent $engine) "$repo/strings"
    if (Test-Path $dir) { $folders += $dir } else { Write-Host "not checked out beside the engine: $repo" }
}

$behind = 0
foreach ($folder in $folders) {
    foreach ($kind in @(@{ full = "ko.txt"; prefix = ""; game = $false }, @{ full = "editor.ko.txt"; prefix = "editor."; game = $false }, @{ full = "en.txt"; prefix = ""; game = $true })) {
        $full = Join-Path $folder $kind.full
        if (-not (Test-Path $full)) { continue }
        # en.txt means game text, where keys are names; a UI folder has no en.txt (English is in the code)
        $game = $kind.game
        if (-not $game -and $kind.prefix -eq "" -and (Test-Path (Join-Path $folder "en.txt"))) { continue }
        $want = Get-Keys $full $game
        foreach ($file in Get-ChildItem $folder -Filter "$($kind.prefix)*.txt") {
            $code = $file.BaseName.Substring($kind.prefix.Length)
            if ($code.Contains(".") -or $file.Name -eq $kind.full) { continue }
            $have = Get-Keys $file.FullName $game
            $missing = @($want.Keys | Where-Object { -not $have.ContainsKey($_) })
            $unused = @($have.Keys | Where-Object { -not $want.ContainsKey($_) })
            if (-not ($missing.Count -or $unused.Count)) { continue }
            $behind++
            Write-Output "$($file.FullName): $($missing.Count) missing, $($unused.Count) unused"
            if ($List -eq $code) {
                $missing | Sort-Object | ForEach-Object { Write-Output "  + $($want[$_])" }
                $unused | Sort-Object | ForEach-Object { Write-Output "  - $($have[$_])" }
            }
        }
    }
}
Write-Output "$behind language file(s) behind"
