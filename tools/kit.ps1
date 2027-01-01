# Adds a module kit to a game project (docs/MODULES.md "Kits"): its modules, its systems and settings on one object kind in
# assets/game.compose, its rows in assets/tables/flow.table and its files in assets/. What is already there is kept as it is.
#   pwsh tools/kit.ps1 list
#   (a kit whose kit.txt names its kind, like match, needs no -Kind)
#   pwsh tools/kit.ps1 add <kit> -Project <folder> -Kind <object kind> [-ModulesFrom <folder holding module-<name> checkouts>]
param(
    [Parameter(Mandatory = $true, Position = 0)][ValidateSet("list", "add")][string]$Command,
    [Parameter(Position = 1)][string]$Kit = "",
    [string]$Project = "",
    [string]$Kind = "",
    [string]$ModulesFrom = ""
)
$ErrorActionPreference = "Stop"
trap {
    Write-Host "error: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
$kits = Join-Path $PSScriptRoot "kits"
$utf8 = New-Object Text.UTF8Encoding $false

function Read-Kit([string]$name) {
    $dir = Join-Path $kits $name
    if (-not $name -or -not (Test-Path (Join-Path $dir "kit.txt"))) { throw "no kit '$name' (pwsh tools/kit.ps1 list)" }
    $info = @{ name = $name; dir = $dir; title = $name; summary = ""; kind = ""; modules = @() }
    foreach ($line in [IO.File]::ReadAllLines((Join-Path $dir "kit.txt"))) {
        if ($line -match '^(title|summary|kind)\s+(.+)$') { $info[$Matches[1]] = $Matches[2].Trim() }
        elseif ($line -match '^modules\s+(.+)$') { $info.modules = @($Matches[1].Trim() -split '\s+') }
    }
    return $info
}

function Read-Lines([string]$path) {
    $list = New-Object System.Collections.Generic.List[string]
    if (Test-Path $path) { $list.AddRange([IO.File]::ReadAllLines($path)) }
    return , $list
}

function Write-Lines([string]$path, $lines) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $path) | Out-Null
    [IO.File]::WriteAllText($path, (($lines -join "`n") + "`n"), $utf8)
}

# [first, end) of the block that starts at the unindented line $head; end is after its last indented, non-comment line
function Find-Block($lines, [string]$head) {
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i].TrimEnd() -ne $head) { continue }
        $end = $i + 1
        for ($j = $i + 1; $j -lt $lines.Count; $j++) {
            $t = $lines[$j].Trim()
            if (-not $t -or $t.StartsWith("#")) { continue }
            if ($lines[$j] -notmatch '^\s') { break }
            $end = $j + 1
        }
        return @($i, $end)
    }
    return $null
}

# The kit's "use" blocks (with the comments above them) of its "kind @"
function Get-Uses($lines) {
    $block = Find-Block $lines "kind @"
    $uses = @()
    $comments = @()
    for ($i = $block[0] + 1; $i -lt $block[1]; $i++) {
        $line = $lines[$i]
        if ($line -match '^\s*#') { $comments += $line }
        elseif ($line -match '^  use\s+(\S+)') {
            $uses += @{ system = $Matches[1]; lines = @($comments) + $line }
            $comments = @()
        } elseif ($uses.Count) { $uses[-1].lines += $line }
    }
    return $uses
}

function Merge-Composition($info) {
    $path = Join-Path $Project "assets/game.compose"
    $source = Read-Lines (Join-Path $info.dir "game.compose")
    $lines = Read-Lines $path
    if (-not $lines.Count) {
        $lines.Add("# Which systems each kind has and the order they step (engine docs/MODULES.md `"Composition`").")
        $lines.Add("@format compose 1")
    }
    if (-not (Find-Block $lines "kind $Kind")) {
        $order = Find-Block $lines "order"
        $at = if ($order) { $order[0] } else { $lines.Count }
        $lines.InsertRange($at, [string[]]@("", "kind $Kind", ""))
    }
    foreach ($use in Get-Uses $source) {
        $block = Find-Block $lines "kind $Kind"
        $there = $false
        for ($i = $block[0] + 1; $i -lt $block[1]; $i++) {
            if ($lines[$i] -match "^\s+use\s+$([regex]::Escape($use.system))\s*$") { $there = $true }
        }
        if ($there) { Write-Host "  $Kind already uses $($use.system): its settings are left as they are"; continue }
        $lines.InsertRange($block[1], [string[]]$use.lines)
        Write-Host "  $Kind uses $($use.system)"
    }
    if (-not (Find-Block $lines "order")) { $lines.Add(""); $lines.Add("order") }
    $wanted = @()
    $block = Find-Block $source "order"
    for ($i = $block[0] + 1; $i -lt $block[1]; $i++) { $wanted += $source[$i].Trim() }
    foreach ($name in $wanted) {
        $block = Find-Block $lines "order"
        $there = $false
        $at = $block[1]
        for ($i = $block[0] + 1; $i -lt $block[1]; $i++) {
            if ($lines[$i].Trim() -eq $name) { $there = $true }
            if ($lines[$i].Trim() -eq "flow" -and $name -ne "flow") { $at = $i } # flow rows see this tick's events
        }
        if (-not $there) { $lines.Insert($at, "  $name") }
    }
    Write-Lines $path $lines
}

function Merge-Rows($info) {
    $path = Join-Path $Project "assets/tables/flow.table"
    $lines = Read-Lines $path
    if (-not $lines.Count) {
        $lines.Add("# MealKit table (FlowRow). Edit it in the editor's [Tables] panel or import a CSV there.")
        $lines.Add("@format table 1")
    }
    $have = @{}
    foreach ($line in $lines) { if ($line -match '^row\s+(\S+)') { $have[$Matches[1]] = $true } }
    $take = $false
    foreach ($line in [IO.File]::ReadAllLines((Join-Path $info.dir "flow.table"))) {
        if ($line -match '^row\s+(\S+)') {
            $take = -not $have.ContainsKey($Matches[1])
            if ($take) { $lines.Add(""); Write-Host "  flow row $($Matches[1])" }
            else { Write-Host "  flow row $($Matches[1]) is already there" }
        }
        if ($take -and $line.Trim()) { $lines.Add($line) }
    }
    Write-Lines $path $lines
}

# The kit's own asset files (assets/ in the kit): a file the project already has stays as it is
function Copy-Assets($info) {
    $from = Join-Path $info.dir "assets"
    if (-not (Test-Path $from)) { return }
    foreach ($file in Get-ChildItem $from -Recurse -File) {
        $relative = $file.FullName.Substring($from.Length + 1)
        $to = Join-Path (Join-Path $Project "assets") $relative
        $shown = "assets/" + $relative.Replace("\", "/")
        if (Test-Path $to) { Write-Host "  $shown is already there"; continue }
        New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
        Copy-Item $file.FullName $to
        Write-Host "  $shown"
    }
}

if ($Command -eq "list") {
    foreach ($dir in Get-ChildItem $kits -Directory | Sort-Object Name) {
        $info = Read-Kit $dir.Name
        Write-Host "$($info.name): $($info.summary) (modules $($info.modules -join ', '))"
    }
    exit 0
}

$info = Read-Kit $Kit
if (-not $Project) { $Project = (Get-Location).Path }
$Project = (Resolve-Path $Project).Path
if (-not (Test-Path (Join-Path $Project "mealkit.project"))) { throw "$Project has no mealkit.project" }
if ($info.kind) { # a kit of match and view systems only fits the match itself
    if ($Kind -and $Kind -ne $info.kind) { throw "the kit '$Kit' is for the kind '$($info.kind)', not '$Kind'" }
    $Kind = $info.kind
} elseif ($Kind -eq "Match") { throw "the kit '$Kit' is for an object kind, not for 'Match' (the match itself)" }
if ($Kind -notmatch '^[A-Za-z_]\w*$') { throw "-Kind <object kind> is needed: one the game code syncs or places" }

foreach ($module in $info.modules) {
    if (Test-Path (Join-Path $Project "modules/$module/module.txt")) { Write-Host "  module $module is already there"; continue }
    $spec = if ($ModulesFrom) { Join-Path (Resolve-Path $ModulesFrom).Path "module-$module" } else { $module }
    & (Get-Process -Id $PID).Path -NoProfile -File (Join-Path $PSScriptRoot "module.ps1") add -Project $Project $spec
    if ($LASTEXITCODE -ne 0) { throw "could not add the module $module" }
}
Copy-Assets $info
# Conversations and quests are only seen where the game code draws them: the templates arena, coop and racing do, a game of your own may not
function Test-GameDraws([string]$pattern) {
    foreach ($dir in "source", "app", "view") {
        $from = Join-Path $Project $dir
        if (-not (Test-Path $from)) { continue }
        if (Get-ChildItem $from -Recurse -File | Where-Object { $_.Extension -in ".h", ".cpp" } | Select-String -Pattern $pattern -List | Select-Object -First 1) { return $true }
    }
    return $false
}
if ($info.modules -contains "dialogue" -and -not (Test-GameDraws 'dialogue/view/Dialogue(Box|View)\.h')) {
    Write-Warning "this game's code draws no conversations, so nobody will see them: add dialogue::Box to GameSession (modules/dialogue/docs/index.md `"Designer surface`")"
}
if ($info.modules -contains "quest" -and -not (Test-GameDraws 'quest/view/QuestView\.h')) {
    Write-Warning "this game's code draws no quest tracker: fill quest::QuestVm in GameSession (modules/quest/docs/index.md)"
}
Merge-Composition $info
Merge-Rows $info
Write-Host "Added the kit '$($info.name)' to $Kind. The game code has to run the composition for this kind (docs/MODULES.md `"Composition`"), then be built again."
