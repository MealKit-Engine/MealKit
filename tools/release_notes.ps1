# Writes the release notes MkManager shows, from the changelog: every entry dated since the release before (docs/CHANGELOG.md and docs/changelog/),
# newest first, with what was built and without how it was checked or what is left. MealKit-Releases' workflow attaches the file to the release.
#   pwsh -NoProfile -File tools/release_notes.ps1 -Out <file.md> [-Since 2026-12-26]      without -Since: the newest ten entries
# -Before <file.md>: the notes of the release before. Entries it has are left out: two releases on one day share the date of -Since
param([Parameter(Mandatory = $true)][string]$Out, [string]$Since = "", [string]$Before = "")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if ($Since -and $Since -notmatch '^\d{4}-\d\d-\d\d$') { Write-Host "[MealKit] -Since is a date, like 2026-12-26"; exit 1 }
if ($Before -and -not (Test-Path -LiteralPath $Before)) { Write-Host "[MealKit] $Before not found"; exit 1 }
$told = @(if ($Before) { [regex]::Matches([IO.File]::ReadAllText((Resolve-Path -LiteralPath $Before).ProviderPath), '(?m)^## ([^\r\n]+)') | ForEach-Object { $_.Groups[1].Value.Trim() } })
$texts = @(Get-ChildItem (Join-Path $root "docs/changelog") -Filter *.md | Where-Object { $_.Name -ne "README.md" } | Sort-Object Name -Descending | ForEach-Object { [IO.File]::ReadAllText($_.FullName) })
$texts += [IO.File]::ReadAllText((Join-Path $root "docs/CHANGELOG.md"))
$notes = @()
foreach ($text in $texts) {
    foreach ($entry in ($text.Replace("`r`n", "`n") -split '(?m)^(?=## )')) {
        if ($entry -notmatch '^## (.+?) \((\d{4}-\d\d-\d\d)[^\n]*\)') { continue }
        $title = $Matches[1]
        $date = $Matches[2]
        if ($told -ccontains $title.Trim()) { continue }
        if ($Since) { if ([string]::CompareOrdinal($date, $Since) -lt 0) { continue } } elseif ($notes.Count -ge 10) { break }
        $body = @($entry -split "`n" | Select-Object -Skip 1 | Where-Object { $_ -match '\S' -and $_ -notmatch '^\s*- (\*\*)?(Checked|Not checked|Left out|Left|Decided|Not done|What''s left)\b' })
        $notes += "## $title`n`n" + ($body -join "`n")
    }
}
$version = [IO.File]::ReadAllText((Join-Path $root "VERSION")).Trim()
if (-not $notes.Count) { $notes = @("Fixes only.") }
[IO.File]::WriteAllText([IO.Path]::GetFullPath((Join-Path (Get-Location).Path $Out)), "# MealKit Engine $version`n`n" + ($notes -join "`n`n") + "`n")
Write-Host "[MealKit] ${Out}: $($notes.Count) entries"
