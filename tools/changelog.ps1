# Moves the entries of docs/changelog/ (one file per change) to the top of docs/CHANGELOG.md, newest file name first, and deletes the files.
#   pwsh -NoProfile -File tools/changelog.ps1 [-Check]      -Check: only looks whether each file starts with a "## " heading and is named <date>-<topic>.md
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$log = Join-Path $root "docs/CHANGELOG.md"
$check = $args -contains "-Check"
$files = @(Get-ChildItem (Join-Path $root "docs/changelog") -Filter *.md | Where-Object { $_.Name -ne "README.md" } | Sort-Object Name -Descending)
$entries = @()
$bad = 0
foreach ($f in $files) {
    $text = [IO.File]::ReadAllText($f.FullName).Replace("`r`n", "`n").Trim()
    if ($f.Name -notmatch '^\d{4}-\d\d-\d\d-[a-z0-9-]+\.md$') { Write-Host "FAIL $($f.Name): the name is not <date>-<topic>.md"; $bad++ }
    if (-not $text.StartsWith("## ")) { Write-Host "FAIL $($f.Name): the first line is not a '## ' heading"; $bad++ }
    $entries += $text
}
if ($bad) { exit 1 }
if ($check -or -not $files) { Write-Host "OK changelog: $($files.Count) entries waiting"; exit 0 }
$old = [IO.File]::ReadAllText($log).Replace("`r`n", "`n")
$at = $old.IndexOf("`n## ")
if ($at -lt 0) { throw "docs/CHANGELOG.md has no '## ' heading" }
[IO.File]::WriteAllText($log, $old.Substring(0, $at + 1) + ($entries -join "`n`n") + "`n`n" + $old.Substring($at + 1))
$files | Remove-Item
Write-Host "OK changelog: $($files.Count) entries moved to docs/CHANGELOG.md"
