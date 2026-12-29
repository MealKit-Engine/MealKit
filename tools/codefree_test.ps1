# Code-free task tests (docs/MODULES.md "Composition"): does by script what a designer does by editing data only, and checks the result with a
# game exe that is never rebuilt. Each task gets a fresh copy of the sample's data; the sample itself is not touched.
#   pwsh tools/codefree_test.ps1 [-Exe <sandbox_headless>] [-Out <folder>]    (default: the Release build, build/codefree)
# Prints one line per task; exit code 1 if one fails. A person trying the same tasks in the editor: docs/ROADMAP_HUMAN.md.
param(
    [string]$Exe = "",
    [string]$Out = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "build_dirs.ps1")
$exeSuffix = if ($env:OS -eq "Windows_NT") { ".exe" } else { "" }
if (-not $Exe) { $Exe = Join-Path (Get-BuildBin $root "Release") "sandbox_headless$exeSuffix" }
$Exe = (Resolve-Path $Exe).Path
if (-not $Out) { $Out = Join-Path $root "build/codefree" }
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$sample = (Resolve-Path (Join-Path $root "samples/sandbox")).Path
$project = Join-Path $Out "project"
$utf8 = New-Object Text.UTF8Encoding $false
$failed = @()

# What a designer edits, and the module files the game reads. Pictures, sounds and code stay where they are
function Reset-Project {
    if (Test-Path $project) { Remove-Item -Recurse -Force $project }
    New-Item -ItemType Directory -Force (Join-Path $project "modules") | Out-Null
    Copy-Item (Join-Path $sample "mealkit.project") $project
    Copy-Item -Recurse (Join-Path $sample "assets") (Join-Path $project "assets")
    foreach ($module in Get-ChildItem (Join-Path $sample "modules") -Directory) {
        $to = Join-Path $project "modules/$($module.Name)"
        New-Item -ItemType Directory -Force $to | Out-Null
        Copy-Item (Join-Path $module.FullName "module.txt") $to
        if (Test-Path (Join-Path $module.FullName "assets")) { Copy-Item -Recurse (Join-Path $module.FullName "assets") $to }
    }
}

function Read-Data([string]$path) { return [IO.File]::ReadAllText((Join-Path $project "assets/$path")).Replace("`r`n", "`n") }
function Write-Data([string]$path, [string]$text) {
    $file = Join-Path $project "assets/$path"
    New-Item -ItemType Directory -Force (Split-Path -Parent $file) | Out-Null
    [IO.File]::WriteAllText($file, $text, $utf8)
}
# Fails when the sample no longer has the text, so a changed sample can't make a task test nothing
function Edit-Data([string]$path, [string]$old, [string]$new) {
    $text = Read-Data $path
    if (-not $text.Contains($old)) { throw "assets/$path has no '$old' any more: change the task" }
    Write-Data $path $text.Replace($old, $new)
}
function Add-Row([string]$text) { Write-Data "tables/flow.table" ((Read-Data "tables/flow.table") + "`n$text`n") }

function Run-Game([string[]]$arguments) {
    $ErrorActionPreference = "Continue"
    $output = @(& $Exe --project $project --seed 7 @arguments 2>&1 | ForEach-Object { "$_" })
    return @{ code = $LASTEXITCODE; lines = $output; text = $output -join "`n" }
}

# The checks of a scenario file (game/Scenario.h) on the edited data; "" = all right
function Test-Scenario([string[]]$checks) {
    $file = Join-Path $project "task.scenario"
    [IO.File]::WriteAllText($file, "seed 7`n" + ($checks -join "`n") + "`n", $utf8)
    $run = Run-Game @("--test", $file)
    $wrong = @($run.lines | Where-Object { $_ -match '\]\[ERROR\]|^SCENARIO FAIL' })
    if ($run.code -ne 0 -or $wrong.Count) { return "exit $($run.code): " + ($wrong -join "; ") }
    return ""
}

function Invoke-Task([string]$name, [scriptblock]$body) {
    Reset-Project
    try { $problem = "$(& $body)" } catch { $problem = $_.Exception.Message }
    if ($problem) {
        $script:failed += $name
        Write-Host "FAIL $name`: $problem" -ForegroundColor Red
    } else { Write-Host "ok   $name" }
}

Invoke-Task "Two short rounds instead of one long one" {
    Edit-Data "game.compose" "    roundLength 120" "    roundLength 5"
    Edit-Data "game.compose" "    rounds 1" "    rounds 2"
    $run = Run-Game @("--bots", "2", "--exit-tick", "1200", "--final-state")
    if ($run.text -match '\]\[ERROR\]') { return $run.text }
    if ($run.text -notmatch '(?m)^ROUND 1 ticks 150 ' -or $run.text -notmatch '(?m)^ROUND 2 ticks 150 ') { return "no two rounds of 5 s: " + (@($run.lines -match '^ROUND') -join "; ") }
}

Invoke-Task "Take health off the players" {
    Edit-Data "game.compose" "  use health`n    maxHealth @effects.maxHealth`n    damageTaken @effects.damageTaken`n" ""
    Edit-Data "game.compose" "  effects`n  health`n" "  effects`n"
    Edit-Data "tables/flow.table" "row combat_poison`nwhen effects.tick`nrun health.damage`namount 1`n" ""
    Test-Scenario @("tick 5s parts[0].flow.phase == Playing")
}

Invoke-Task "A flow row: everyone is tough when the round starts" {
    Add-Row "row start_tough`nwhen matchflow.roundStart`nrun effects.apply`ntarget All`namount 4"
    Test-Scenario @("tick 2.9s parts[9].list.active[0].def == 0", "tick 3.1s parts[9].list.active[0].def == 4")
}

Invoke-Task "A new conversation whose choice does something" {
    Write-Data "dialogue/shop.dialogue" "@format dialogue 1`n=== shop.open`nSeller: Poison?`n-> Yes.`n    Seller: Here. <<event bought>>`n-> No.`n"
    Edit-Data "tables/flow.table" "with host.hello" "with shop.open"
    Edit-Data "game.compose" "    choiceTime 12" "    choiceTime 2"
    Add-Row "row bought_poison`nwhen dialogue.event`nfrom bought`nrun effects.apply`ntarget All`namount 3"
    Test-Scenario @("tick 4.9s parts[9].list.active[0].def == 0", "tick 5.2s parts[9].list.active[0].def == 3")
}

Invoke-Task "Add the dialogue kit" {
    Edit-Data "game.compose" "  use dialogue`n    lineTime 6`n    choiceTime 12`n    charsPerSecond 40`n" ""
    Edit-Data "game.compose" "  dialogue`n" ""
    $table = Read-Data "tables/flow.table"
    Write-Data "tables/flow.table" $table.Substring(0, $table.IndexOf("# the host says hello"))
    Remove-Item -Recurse -Force (Join-Path $project "assets/dialogue")
    $output = & (Get-Process -Id $PID).Path -NoProfile -File (Join-Path $PSScriptRoot "kit.ps1") add dialogue -Project $project 2>&1
    if ($LASTEXITCODE -ne 0) { return "kit.ps1: $output" }
    # the kit puts dialogue after the systems Match already has: matchflow and quest, then dialogue
    Test-Scenario @("tick 2.9s parts[2].talk.line == 4294967295", "tick 3.1s parts[2].talk.line == 0")
}

Invoke-Task "Add the quest kit" {
    # a project without dialogue and quests: their files, systems and rows go, the kit brings its own
    Edit-Data "game.compose" "  use dialogue`n    lineTime 6`n    choiceTime 12`n    charsPerSecond 40`n" ""
    Edit-Data "game.compose" "  use quest`n" ""
    Edit-Data "game.compose" "  dialogue`n  quest`n" ""
    Edit-Data "game.compose" "    roundLength 120" "    roundLength 20"
    $table = Read-Data "tables/flow.table"
    Write-Data "tables/flow.table" $table.Substring(0, $table.IndexOf("# the host says hello"))
    foreach ($folder in "dialogue", "quest") { Remove-Item -Recurse -Force (Join-Path $project "assets/$folder") }
    $output = & (Get-Process -Id $PID).Path -NoProfile -File (Join-Path $PSScriptRoot "kit.ps1") add quest -Project $project 2>&1
    if ($LASTEXITCODE -ne 0) { return "kit.ps1: $output" }
    # nobody presses: the guide's question answers itself with the first choice, "Of course", after choiceTime. Match has matchflow, dialogue, quest
    Test-Scenario @("tick 3.1s parts[1].talk.line == 0", "tick 3.1s parts[2].log.quests[0].status != Active", "tick 16s parts[2].log.quests[0].status == Active",
        "tick 23.2s parts[2].log.quests[0].status == Completed", "tick 23.2s parts[1].story.bits[0] != 0")
}

Invoke-Task "A row sends a waiting lift" {
    # the lift of the sandbox stands still until something calls it, and one row does: "to" names the tag of the object that acts
    Edit-Data "scenes/arena.scene" "field stopped false" "field stopped true"
    Edit-Data "scenes/arena.scene" "field tag `n" "field tag lift`n"
    Add-Row "row lift_go`nwhen matchflow.roundStart`nrun objects.platform.go`nto lift"
    Test-Scenario @("tick 2.9s parts[21].distance == 0", "tick 9s parts[21].distance > 1000")
}

# Mistakes: the game says what is wrong by name and still runs, without the systems
$mistakes = @(
    @{ name = "a system's name"; file = "game.compose"; old = "  use health"; new = "  use helth"; says = "no system 'helth'" }
    @{ name = "a setting's name"; file = "game.compose"; old = "    roundLength 120"; new = "    roundLenght 120"; says = "roundLenght" }
    @{ name = "a system missing from the order"; file = "game.compose"; old = "`n  cooldown`n"; new = "`n"; says = "'cooldown' is used but missing from the order" }
    @{ name = "an event's name"; file = "tables/flow.table"; old = "when effects.tick"; new = "when effects.tikc"; says = "no event 'effects.tikc'" }
    @{ name = "a conversation's name"; file = "tables/flow.table"; old = "with host.hello"; new = "with host.helo"; says = "host.helo" }
)
foreach ($m in $mistakes) {
    Invoke-Task "A mistake in $($m.name) is named" {
        Edit-Data $m.file $m.old $m.new
        $run = Run-Game @("--exit-tick", "60")
        if ($run.code -ne 0) { return "exit $($run.code)" }
        if (-not (@($run.lines -match '\]\[ERROR\]') | Where-Object { $_.Contains($m.says) })) { return "no error with `"$($m.says)`": " + (@($run.lines -match '\]\[(ERROR|WARN )\]') -join "; ") }
    }
}

if ($failed.Count) {
    Write-Host "Code-free tasks FAILED: $($failed.Count)" -ForegroundColor Red
    exit 1
}
Write-Host "Code-free tasks PASS" -ForegroundColor Green
exit 0
