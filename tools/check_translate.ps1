# Runs tools/translate.ps1 over a small made-up project: what it may write and what it must leave alone.
#   pwsh -NoProfile -File tools/check_translate.ps1      (Windows PowerShell 5.1 or PowerShell 7)
$ErrorActionPreference = "Stop"
$script = Join-Path $PSScriptRoot "translate.ps1"
$shell = (Get-Process -Id $PID).Path
$utf8 = New-Object Text.UTF8Encoding($false)
$game = Join-Path ([IO.Path]::GetTempPath()) ("mealkit-translate-" + [guid]::NewGuid().ToString("N"))
$script:failed = 0

function Put([string]$file, [string]$text) {
    $path = Join-Path $game $file
    New-Item -ItemType Directory -Force (Split-Path -Parent $path) | Out-Null
    [IO.File]::WriteAllText($path, $text, $utf8)
}
function Get([string]$file) { [IO.File]::ReadAllText((Join-Path $game $file), $utf8) }
function Run { $out = & $shell -NoProfile -ExecutionPolicy Bypass -File $script @args -Project $game; return @{ code = $LASTEXITCODE; text = ($out -join "`n") } }
function Expect([string]$what, [bool]$ok) { if (-not $ok) { Write-Host "FAIL $what"; $script:failed++ } }

try {
    Put "mealkit.project" "name t`nlanguage en`n"
    Put "assets/strings/en.txt" "@format strings 1`n# the menu`nmenu.start = Start`nmenu.score = {score} points`nmenu.quit = Quit`n"
    Put "assets/strings/de.txt" "menu.quit = Ende`n"

    Put "d.json" '{"menu.start":"Los","menu.score":"{punkte} Punkte","menu.quit":"Beenden"}'
    $r = Run write -Language de -From (Join-Path $game "d.json")
    Expect "write refuses a changed placeholder and a hand-written line" ($r.code -eq 1 -and $r.text.Contains("1 written") -and $r.text.Contains("2 refused"))
    Expect "a new line goes where the source has it, the hand-written one stays" ((Get "assets/strings/de.txt") -ceq "menu.start = Los`nmenu.quit = Ende`n")

    $r = Run todo -Language de
    Expect "todo lists the line that is still missing" ($r.text.Contains("menu.score") -and -not $r.text.Contains("menu.start"))

    Put "assets/strings/en.txt" "@format strings 1`nmenu.start = Begin`nmenu.score = {score} points`nmenu.quit = Leave`n"
    Put "d.json" '{"menu.start":"Beginnen","menu.quit":"Verlassen"}'
    $r = Run write -Language de -From (Join-Path $game "d.json")
    $de = Get "assets/strings/de.txt"
    Expect "a changed source renews a draft and only suggests for a reviewed line" ($r.code -eq 0 -and $de.Contains("menu.start = Beginnen") -and $de.Contains("menu.quit = Ende"))

    $r = Run approve -Language de -All
    Expect "approve -All leaves a line whose source changed" ($r.text.Contains("1 line(s) marked") -and (Get "art/translations/de.txt").Contains("Verlassen"))
    $r = Run approve -Language de -Keys menu.quit -UseSuggestion
    Expect "approve -UseSuggestion takes the suggestion" ($r.code -eq 0 -and (Get "assets/strings/de.txt").Contains("menu.quit = Verlassen"))

    Put "assets/strings/de.txt" (((Get "assets/strings/de.txt") -replace "Beginnen", "Starten") + "menu.score = Punkte`n")
    $r = Run check -Languages de
    Expect "check fails on a hand-written line without its placeholder" ($r.code -eq 1 -and $r.text.Contains("menu.score"))

    $r = Run write -Language fr -From (Join-Path $game "d.json")
    Expect "a new language file takes the source's layout" ($r.code -eq 0 -and (Get "assets/strings/fr.txt").Contains("@format strings 1`nmenu.start = Beginnen"))
} finally {
    Remove-Item -Recurse -Force $game -ErrorAction SilentlyContinue
}
if ($script:failed) { Write-Host "check_translate: $script:failed problem(s)"; exit 1 }
Write-Host "check_translate: OK"
exit 0
