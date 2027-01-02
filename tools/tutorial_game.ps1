# Builds the game of the manual's tutorial "an anime co-op game" (MealKit-Docs getting_started/anime_coop_game.md): Star Shrine.
#   pwsh -NoProfile -File tools\tutorial_game.ps1 -Path <empty folder outside the engine> [-Config Export]
# It makes a co-op project from this engine and its locked sample, puts the tutorial's text files (tools\tutorial_game\) in,
# bakes the navigation mesh and exports. The folder export\<system>\StarShrine is the whole game: zip it and send it.
# One difference from the tutorial: the character stays the sample's own figure (the tutorial's VRM test model is not shipped),
# so the keeper's picture is a --portrait of that figure. Nothing here uploads or releases anything.
param(
    [Parameter(Mandatory = $true)][string]$Path,
    [string]$Config = "Export"
)
$ErrorActionPreference = "Stop"
$engine = (Resolve-Path (Split-Path -Parent $PSScriptRoot)).Path
$overlay = Join-Path $PSScriptRoot "tutorial_game"
$ps = (Get-Process -Id $PID).Path
$onWindows = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
$exe = if ($onWindows) { ".exe" } else { "" }

function Run([string]$what, [scriptblock]$step) {
    Write-Host "== $what"
    & $step
    if ($LASTEXITCODE -ne 0) { Write-Error "$what failed ($LASTEXITCODE)"; exit 1 }
}
$utf8 = New-Object System.Text.UTF8Encoding $false
function Read-Text([string]$file) { return [IO.File]::ReadAllText($file).Replace("`r`n", "`n") }
function Write-Text([string]$file, [string]$text) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $file) | Out-Null
    [IO.File]::WriteAllText($file, $text, $utf8)
}
# Replaces one whole line; stops when the sample no longer has it
function Set-Line([string]$file, [string]$pattern, [string]$line) {
    $text = Read-Text $file
    if ($text -notmatch "(?m)^$pattern.*$") { throw "$file has no line matching '$pattern': the tutorial or the sample changed" }
    Write-Text $file ([regex]::Replace($text, "(?m)^$pattern.*$", $line))
}

Run "New project (coop)" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "new_project.ps1") -Name StarShrine -Path $Path -Template coop -Language en }
$game = Join-Path $Path "StarShrine"
$assets = Join-Path $game "assets"

Write-Host "== The tutorial's files"
# The sample's goal goes away; two chasers stay in the middle, moved aside
$sceneFile = Join-Path $assets "scenes/hills.scene"
$blocks = (Read-Text $sceneFile) -split "(?m)(?=^entity$)"
$removed = 0
$moved = 0
$kept = foreach ($block in $blocks) {
    if ($block -match "(?m)^name (Goal|Goal Plank \d+|Chasers Goal)$") { $removed++; continue }
    if ($block -match "(?m)^name Chasers Middle$") { $moved++; $block = $block -replace "(?m)^position .*$", "position 12 2.34 14" }
    $block
}
if ($removed -ne 8 -or $moved -ne 1) { throw "hills.scene: expected to remove 8 objects and move 1, got $removed and $moved" }
Write-Text $sceneFile ((($kept -join "").TrimEnd("`n")) + "`n`n" + (Read-Text (Join-Path $overlay "shrine.entities")))

Write-Text (Join-Path $assets "game.compose") (Read-Text (Join-Path $overlay "game.compose"))
Write-Text (Join-Path $assets "tables/flow.table") (Read-Text (Join-Path $overlay "flow.table"))
Write-Text (Join-Path $assets "dialogue/shrine.dialogue") (Read-Text (Join-Path $overlay "shrine.dialogue"))
Write-Text (Join-Path $assets "quest/lanterns.quest") (Read-Text (Join-Path $overlay "lanterns.quest"))
$portraits = Join-Path $assets "textures/portraits"
New-Item -ItemType Directory -Force $portraits | Out-Null
Copy-Item (Join-Path $overlay "keeper.png") $portraits
Set-Line (Join-Path $assets "view.tuning") "pawn\.aiColor " "pawn.aiColor #6A4A9C"
Set-Line (Join-Path $assets "strings/en.txt") "game\.title " "game.title = Star Shrine"
Set-Line (Join-Path $assets "strings/ko.txt") "game\.title " "game.title = Star Shrine"

# The navigation mesh, so the chasers know the way around the new objects (the tutorial does this with MkRender's View menu)
$os = if ($onWindows) { "windows" } elseif ($IsMacOS) { "macos" } else { "linux" }
$baker = Join-Path $engine "build/$os/Editor/bin/mealkit_navbake$exe"
if (-not (Test-Path $baker)) {
    Run "Engine editor build (for mealkit_navbake)" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "build.ps1") -Project $engine -Config Editor -Target mealkit_navbake }
}
Run "Bake the navigation mesh" { & $baker --project $game --scene assets/scenes/hills.scene }

Run "$Config" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "build.ps1") -Project $game -Config $Config }
Write-Host "Done: $(Join-Path $game "export/$os/StarShrine")"
