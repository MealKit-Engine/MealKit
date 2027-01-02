# What the translations lack: every language file compared with the complete one beside it (ko.txt, editor.ko.txt, and en.txt for
# game text), in the engine, its templates, its samples with their modules and the suite repositories checked out beside it, and
# the New Project names and summaries (templates/templates.txt). A mod's own text (samples/*/mods-example) and the manual are not here.
#   pwsh -NoProfile -File tools/translation_status.ps1             one line per folder and language that is behind
#   pwsh -NoProfile -File tools/translation_status.ps1 -List ja    the lines themselves, to translate
#   pwsh -NoProfile -File tools/translation_status.ps1 -Check      exit code 1 when a text is missing in any language, or a repository
#                                                                 to look at is not there (1.0 checklist G6)
# missing: a text without a line (shown in English). unused: a line whose English text is gone or has changed.
# The manual's pages have their own report: MealKit-Docs tools/build.py status. Only Korean has to be complete (check_strings.ps1).
param([string]$List = "", [switch]$Check)
$ErrorActionPreference = "Stop"
$engine = Split-Path -Parent $PSScriptRoot
$languages = "ko", "ja", "zh-Hans", "zh-Hant", "es", "fr", "de", "pt-BR"
$incomplete = 0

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
$folders += Get-ChildItem "$engine/templates/*/assets/strings", "$engine/samples/*/assets/strings", "$engine/samples/*/modules/*/assets/strings" -Directory -ErrorAction SilentlyContinue | ForEach-Object FullName
foreach ($repo in "MkKit", "MkRender", "MkUI", "MkFx", "MkAudio", "MkQA", "MkManager") {
    $dir = Join-Path (Split-Path -Parent $engine) "$repo/strings"
    if (Test-Path $dir) { $folders += $dir } else { $incomplete++; Write-Host "not checked out beside the engine: $repo" }
}
if (-not (Get-ChildItem "$engine/samples/*/assets/strings" -Directory -ErrorAction SilentlyContinue)) { $incomplete++; Write-Host "no samples: run tools/sample.ps1 sync" }

$behind = 0
foreach ($folder in $folders) {
    foreach ($kind in @(@{ full = "ko.txt"; prefix = ""; game = $false }, @{ full = "editor.ko.txt"; prefix = "editor."; game = $false }, @{ full = "en.txt"; prefix = ""; game = $true })) {
        $full = Join-Path $folder $kind.full
        if (-not (Test-Path $full)) { continue }
        # en.txt means game text, where keys are names; a UI folder has no en.txt (English is in the code)
        $game = $kind.game
        if (-not $game -and $kind.prefix -eq "" -and (Test-Path (Join-Path $folder "en.txt"))) { continue }
        $want = Get-Keys $full $game
        foreach ($code in $languages) {
            if (-not (Test-Path (Join-Path $folder "$($kind.prefix)$code.txt"))) { $behind++; $incomplete++; Write-Output "$folder/$($kind.prefix)$code.txt: no file" }
        }
        foreach ($file in Get-ChildItem $folder -Filter "$($kind.prefix)*.txt") {
            $code = $file.BaseName.Substring($kind.prefix.Length)
            if ($code.Contains(".") -or $file.Name -eq $kind.full) { continue }
            $have = Get-Keys $file.FullName $game
            $missing = @($want.Keys | Where-Object { -not $have.ContainsKey($_) })
            $unused = @($have.Keys | Where-Object { -not $want.ContainsKey($_) })
            if (-not ($missing.Count -or $unused.Count)) { continue }
            $behind++
            if ($missing.Count) { $incomplete++ }
            Write-Output "$($file.FullName): $($missing.Count) missing, $($unused.Count) unused"
            if ($List -eq $code) {
                $missing | Sort-Object | ForEach-Object { Write-Output "  + $($want[$_])" }
                $unused | Sort-Object | ForEach-Object { Write-Output "  - $($have[$_])" }
            }
        }
    }
}
# New Project: every English title, summary and genre of templates.txt has its line in each language
$template = ""
$texts = [ordered]@{}
foreach ($line in [IO.File]::ReadAllLines("$engine/templates/templates.txt")) {
    if ($line -match '^template\s+(\S+)') { $template = $Matches[1] }
    elseif ($line -match '^\s+(title|summary|genre)(\.[A-Za-z-]+)?\s') { $texts["$template $($Matches[1])$($Matches[2])"] = $true }
}
foreach ($key in @($texts.Keys | Where-Object { -not $_.Contains(".") })) {
    $lack = @($languages | Where-Object { -not $texts.Contains("$key.$_") })
    if ($lack.Count) { $behind++; $incomplete++; Write-Output "templates/templates.txt: $key lacks $($lack -join ', ')" }
}
Write-Output "$behind language file(s) behind"
if ($Check -and $incomplete) { exit 1 }
