# Doc drift check (static, no build): paths written in present-state docs must exist, the engine module list must match modules.lock,
# and every workspace note must be listed in notes/README.md with its folder matching its state.
#   pwsh -NoProfile -File tools/check_docs.ps1
# Output: "error: <file>: <message>" lines, then "OK docs ..." or "FAIL docs ...". Exit code 1 on errors.
# Log docs (DECISIONS, CHANGELOG, IOCP_SERVER_DESIGN, notes) keep old paths on purpose and are not scanned for paths.
$ErrorActionPreference = "Stop"
$engine = (Resolve-Path (Split-Path -Parent $PSScriptRoot)).Path
$workspace = Split-Path -Parent $engine
$errors = New-Object System.Collections.Generic.List[string]

# 1. Backticked paths in present-state docs
$docs = @()
$docs += Get-ChildItem (Join-Path $engine "docs") -Filter *.md -File | Where-Object { $_.Name -notin @("DECISIONS.md", "CHANGELOG.md", "IOCP_SERVER_DESIGN.md") }
foreach ($f in @("CLAUDE.md", "README.md", "CONTRIBUTING.md")) { $p = Join-Path $engine $f; if (Test-Path $p) { $docs += Get-Item $p } }
$roots = "docs|tools|engine|modules|cmake|templates"
$pattern = '`((?:' + $roots + ')/[A-Za-z0-9_./+-]+)`'
# Paths that belong to other repositories or are examples (module repos' docs/index.md, MealKit-Contract's docs/CONTRACT.md and docs/FORMATS.md, MkKit's cmake/Golden.cmake, the tools' own repositories, the registry's check_module.ps1)
$otherRepo = '^(docs/index(\.ko)?\.md|docs/CONTRACT\.md|tools/check_module\.ps1|modules/health/|docs/FORMATS\.md|cmake/Golden\.cmake|tools/Mk(UI|Render|Audio|Fx|QA|Kit|Manager)(/|$))'
foreach ($doc in $docs) {
    $text = [System.IO.File]::ReadAllText($doc.FullName)
    foreach ($m in [regex]::Matches($text, $pattern)) {
        $rel = $m.Groups[1].Value.TrimEnd('.', '/')
        if ($rel -match '\*|<|>|\$|\{') { continue }
        if ($rel -match $otherRepo) { continue }
        if (Test-Path (Join-Path $engine $rel)) { continue }
        if (Test-Path (Join-Path $workspace $rel)) { continue }
        $errors.Add("error: $($doc.Name): path does not exist: $rel")
    }
}

# 2. modules.lock vs modules/ vs the module docs
$lock = Join-Path $engine "modules.lock"
if (Test-Path $lock) {
    $names = @()
    foreach ($line in Get-Content $lock) { if ($line -match '^module\s+(\S+)\s') { $names += $Matches[1] } }
    $modulesDoc = [System.IO.File]::ReadAllText((Join-Path $engine "docs/ENGINE_MODULES.md")) + [System.IO.File]::ReadAllText((Join-Path $engine "docs/MODULES.md"))
    foreach ($n in $names) {
        if (-not (Test-Path (Join-Path $engine "modules/$n"))) { $errors.Add("error: modules.lock: modules/$n does not exist (run tools/module.ps1 engine sync)") }
        if ($modulesDoc -notmatch ('(?<![A-Za-z0-9_-])' + [regex]::Escape($n) + '(?![A-Za-z0-9_-])')) { $errors.Add("error: docs/ENGINE_MODULES.md, docs/MODULES.md: module '$n' (modules.lock) is not mentioned") }
    }
}

# 3. Workspace notes: every file is in the index, and the folder matches the state
$notes = Join-Path $workspace "notes"
$index = Join-Path $notes "README.md"
if (Test-Path $index) {
    $rows = @{}
    foreach ($line in Get-Content $index -Encoding UTF8) {
        if ($line -match '^\|\s*\[[^\]]+\]\(([^)]+\.md)\)\s*\|\s*([^|]*)\|') { $rows[$Matches[1]] = $Matches[2].Trim() }
    }
    $files = @()
    $files += Get-ChildItem $notes -Filter *.md -File | Where-Object { $_.Name -ne "README.md" } | ForEach-Object { $_.Name }
    $files += Get-ChildItem (Join-Path $notes "archive") -Filter *.md -File -ErrorAction SilentlyContinue | ForEach-Object { "archive/" + $_.Name }
    foreach ($f in $files) {
        if (-not $rows.ContainsKey($f)) { $errors.Add("error: notes/README.md: $f is not in the index table"); continue }
        $state = $rows[$f]
        $open = ($state -match '^(진행 중|제안|일부|결정 대기)')
        if ($f.StartsWith("archive/") -and $open) { $errors.Add("error: notes/README.md: $f is in archive/ but its state is open ($state)") }
        if (-not $f.StartsWith("archive/") -and -not $open) { $errors.Add("error: notes/README.md: $f is finished ($state): move it to archive/") }
    }
    foreach ($k in $rows.Keys) { if (-not (Test-Path (Join-Path $notes $k))) { $errors.Add("error: notes/README.md: listed file does not exist: $k") } }
}

foreach ($e in $errors) { Write-Host $e }
if ($errors.Count -gt 0) { Write-Host "FAIL docs ($($errors.Count) errors)" -ForegroundColor Red; exit 1 }
Write-Host "OK docs ($($docs.Count) docs checked)"
