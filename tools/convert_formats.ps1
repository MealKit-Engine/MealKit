# Converts a project's engine data files from the old "@format table 1" layout to their own formats (engine 0.9.28, docs/DECISIONS.md
# 2026-11-28 "Tables only for rows of the same shape"). tools\upgrade_project.ps1 calls it; it can also run alone on any folder with assets/:
#   pwsh tools/convert_formats.ps1 -Project <folder> [-DryRun] [-Backup <folder>]
#
#   assets/input.bindings          row <action> + fields       → @format bindings 1: "action <name> [kind]" + indented fields
#   assets/feedback.table          row <reaction> + fields     → assets/game.feedback: "reaction <name>" + indented fields
#   assets/tables/animation.table  row <set>.<state> + fields  → assets/animation/<set>.anim: "state", "clip"/"blend", "-> ...", "event ..."
#   assets/tables/cutscenes.table  row <name> + fields         → assets/cutscenes/<name>.cutscene: fields + "event <seconds> <reaction>"
#   assets/effects/*.fx            format 1 (one emitter)     → format 2: "emitter main" + the fields that differ from the defaults (0.9.64,
#                                  DECISIONS 2026-12-27); sizeStart/sizeKeys/sizeEnd → size, colorStart/colorKeys/colorEnd → color, additive → blend
# Source modules' assets (modules/<name>/assets/...) are converted the same way. Old files go to -Backup (when given) and are removed.
# Values aren't interpreted beyond splitting the packed strings (clip/transitions/events), so a converted file means the same as the table.
param(
    [Parameter(Mandatory = $true)][string]$Project,
    [switch]$DryRun,
    [string]$Backup = ""
)
$ErrorActionPreference = "Stop"
. "$PSScriptRoot\project_common.ps1"

$Project = (Resolve-Path $Project).Path.TrimEnd('\', '/')
$script:converted = 0

# Old table text → ordered list of @{ Id; Fields = ordered list of @(path, value) }
function Read-OldTable([string]$path) {
    $rows = [Collections.Generic.List[object]]::new()
    $row = $null
    foreach ($line in [IO.File]::ReadAllLines($path, $MealKitUtf8)) {
        $t = $line.Trim()
        if ($t -eq "" -or $t.StartsWith("#") -or $t.StartsWith("@")) { continue }
        if ($t -match '^row\s+(\S+)\s*$') {
            $row = @{ Id = $Matches[1]; Fields = [Collections.Generic.List[object]]::new() }
            $rows.Add($row)
            continue
        }
        if (-not $row) { continue }
        $sp = $t.IndexOf(' ')
        if ($sp -lt 0) { $row.Fields.Add(@($t, "")) } else { $row.Fields.Add(@($t.Substring(0, $sp), $t.Substring($sp + 1).Trim())) }
    }
    return , $rows
}

function Is-OldTable([string]$path) {
    foreach ($line in [IO.File]::ReadAllLines($path, $MealKitUtf8)) {
        $t = $line.Trim()
        if ($t -eq "" -or $t.StartsWith("#")) { continue }
        return ($t -match '^@format\s+table\b') -or ($t -match '^row\s')
    }
    return $false
}

function Field($row, [string]$name, [string]$default = "") {
    foreach ($f in $row.Fields) { if ($f[0] -eq $name) { return $f[1] } }
    return $default
}

function Words([string]$s) { return @($s -split '\s+' | Where-Object { $_ -ne "" }) }

function Done([string]$assets, [string]$old, [string[]]$newFiles) {
    $rel = $old.Substring($assets.Length + 1)
    Write-Host ("  {0,-9} {1} -> {2}" -f "converted", $rel, (($newFiles | ForEach-Object { $_.Substring($assets.Length + 1) }) -join ", ")) -ForegroundColor Green
    if (-not $DryRun) {
        if ($Backup) {
            $dst = Join-Path $Backup ($old.Substring($Project.Length + 1))
            New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
            Copy-Item $old $dst -Force
        }
        if (-not ($newFiles -contains $old)) { Remove-Item $old -Force }
    }
    $script:converted++
}

function Write-Out([string]$path, [System.Collections.Generic.List[string]]$lines) {
    if ($DryRun) { return }
    New-Item -ItemType Directory -Force (Split-Path -Parent $path) | Out-Null
    Write-TextFile $path (($lines -join "`n") + "`n")
}

function Convert-Assets([string]$assets) {
    # ---- input.bindings
    $bindings = Join-Path $assets "input.bindings"
    if ((Test-Path $bindings) -and (Is-OldTable $bindings)) {
        $out = [Collections.Generic.List[string]]::new()
        $out.Add('# Input actions and bindings: "action <name> [kind]", then the action''s fields indented (input/Actions.h).')
        $out.Add("@format bindings 1")
        foreach ($r in (Read-OldTable $bindings)) {
            $kind = Field $r "kind"
            $out.Add("")
            $out.Add("action $($r.Id)$(if ($kind) { " $kind" })")
            foreach ($f in $r.Fields) { if ($f[0] -ne "kind" -and $f[1] -ne "") { $out.Add("  $($f[0]) $($f[1])") } }
        }
        Write-Out $bindings $out
        Done $assets $bindings @($bindings)
    }

    # ---- feedback.table → game.feedback
    $feedback = Join-Path $assets "feedback.table"
    if (Test-Path $feedback) {
        $target = Join-Path $assets "game.feedback"
        $out = [Collections.Generic.List[string]]::new()
        $out.Add("# Game feel: what each game event does (editor [Feedback] panel). One block per reaction, fields from feedback::Reaction.")
        $out.Add("@format feedback 1")
        foreach ($r in (Read-OldTable $feedback)) {
            $out.Add("")
            $out.Add("reaction $($r.Id)")
            foreach ($f in $r.Fields) { if ($f[1] -ne "") { $out.Add("  $($f[0]) $($f[1])") } }
        }
        Write-Out $target $out
        Done $assets $feedback @($target)
    }

    # ---- tables/animation.table → animation/<set>.anim
    $anim = Join-Path $assets "tables/animation.table"
    if (Test-Path $anim) {
        $sets = [ordered]@{}
        foreach ($r in (Read-OldTable $anim)) {
            $dot = $r.Id.IndexOf('.')
            if ($dot -le 0) { Write-Host "  skipped   row $($r.Id) in tables/animation.table (id is not <set>.<state>)" -ForegroundColor Yellow; continue }
            $set = $r.Id.Substring(0, $dot)
            if (-not $sets.Contains($set)) { $sets[$set] = [Collections.Generic.List[string]]::new() }
            $o = $sets[$set]
            if ($o.Count -gt 0) { $o.Add("") }
            $o.Add("state $($r.Id.Substring($dot + 1))")
            $clip = @(Words (Field $r "clip"))
            $p1 = Field $r "blendParam"
            $p2 = Field $r "blendParam2"
            if ($clip.Count -le 1) {
                if ($clip.Count -eq 1) { $o.Add("  clip $($clip[0])") }
            } else {
                $stride = if ($p2) { 3 } else { 2 }
                $o.Add("  blend $p1$(if ($p2) { " $p2" })")
                for ($i = 0; $i + $stride - 1 -lt $clip.Count; $i += $stride) { $o.Add("    " + ($clip[$i..($i + $stride - 1)] -join " ")) }
            }
            foreach ($name in "loop", "speed", "blendIn", "rootMotion") {
                $v = Field $r $name
                if ($v -ne "") { $o.Add("  $name $v") }
            }
            $ev = @(Words (Field $r "events"))
            for ($i = 0; $i + 1 -lt $ev.Count; $i += 2) { $o.Add("  event $($ev[$i]) $($ev[$i + 1])") }
            foreach ($t in ((Field $r "transitions") -split ';')) {
                $t = $t.Trim()
                if ($t) { $o.Add("  -> $t") }
            }
        }
        $files = @()
        foreach ($set in $sets.Keys) {
            $path = Join-Path $assets "animation/$set.anim"
            $out = [Collections.Generic.List[string]]::new()
            $out.Add("# Animation states of '$set' (asset/AnimStates.h). The first state is the entry state.")
            $out.Add("@format anim 1")
            $out.Add("")
            foreach ($l in $sets[$set]) { $out.Add($l) }
            Write-Out $path $out
            $files += $path
        }
        Done $assets $anim $files
    }

    # ---- tables/cutscenes.table → cutscenes/<name>.cutscene
    $cut = Join-Path $assets "tables/cutscenes.table"
    if (Test-Path $cut) {
        $files = @()
        foreach ($r in (Read-OldTable $cut)) {
            $path = Join-Path $assets "cutscenes/$($r.Id).cutscene"
            $out = [Collections.Generic.List[string]]::new()
            $out.Add("# Cutscene '$($r.Id)' (asset/Cutscene.h): a camera animation from a glTF file.")
            $out.Add("@format cutscene 1")
            foreach ($f in $r.Fields) { if ($f[0] -ne "events" -and $f[1] -ne "") { $out.Add("$($f[0]) $($f[1])") } }
            $ev = @(Words (Field $r "events"))
            for ($i = 0; $i + 1 -lt $ev.Count; $i += 2) { $out.Add("event $($ev[$i]) $($ev[$i + 1])") }
            Write-Out $path $out
            $files += $path
        }
        Done $assets $cut $files
    }

    # ---- effects/<name>.fx, format 1 → 2 (the reading side is mkfx, third_party/mkfx/src/Effect.cpp; MkFx --convert writes the same)
    $effects = Join-Path $assets "effects"
    if (Test-Path $effects) {
        foreach ($f in Get-ChildItem $effects -Filter *.fx -File) { if (Is-OldEffect $f.FullName) { Convert-Effect $assets $f.FullName } }
    }
}

function Is-OldEffect([string]$path) {
    foreach ($line in [IO.File]::ReadAllLines($path, $MealKitUtf8)) {
        $t = $line.Trim()
        if ($t -eq "" -or $t.StartsWith("#")) { continue }
        return ($t -match '^@format\s+effect\s+1\s*$') -or -not $t.StartsWith("@format")
    }
    return $false
}

# "<start>", "<at> <value> <at> <value> ...", "<end>" → "0 <start>, <at> <value>, ..., 1 <end>"; one value when nothing changes
function Join-Keys([string]$start, [string]$keys, [string]$end) {
    $k = @(Words $keys)
    if ($k.Count -eq 0 -and $start -eq $end) { return $start }
    $points = @("0 $start")
    for ($i = 0; $i + 1 -lt $k.Count; $i += 2) { $points += "$($k[$i]) $($k[$i + 1])" }
    return (($points + "1 $end") -join ", ")
}

$script:effectDefaults = @{ count = "24"; lifetime = "0.6"; lifetimeRandom = "0.3"; radius = "0.1"; direction = "0 1 0"; spread = "0.6"; speed = "4"; speedRandom = "0.5"
    gravity = "6"; drag = "2"; softness = "0.6"; softDepth = "0"; spin = "0" }

function Convert-Effect([string]$assets, [string]$path) {
    $fields = [Collections.Generic.List[object]]::new()
    $look = @{ sizeStart = "0.25"; sizeKeys = ""; sizeEnd = "0.05"; colorStart = "#FFDC8C"; colorKeys = ""; colorEnd = "#FF501400"; additive = "true" }
    $comments = [Collections.Generic.List[string]]::new()
    foreach ($line in [IO.File]::ReadAllLines($path, $MealKitUtf8)) {
        $t = $line.Trim()
        if ($t.StartsWith("#")) { if (-not $t.StartsWith("# MealKit particle effect")) { $comments.Add($t) }; continue }
        if ($t -eq "" -or $t.StartsWith("@")) { continue }
        $w = @($t -split '\s+', 2)
        $value = if ($w.Count -gt 1) { $w[1] } else { "" }
        if ($look.ContainsKey($w[0])) { $look[$w[0]] = $value }
        elseif ($script:effectDefaults[$w[0]] -ne $value) { $fields.Add("  $($w[0]) $value") }
    }
    foreach ($k in "colorStart", "colorKeys", "colorEnd") { $look[$k] = $look[$k] -replace '(?i)(#[0-9A-F]{6})FF\b', '$1' } # opaque: written without the FF
    $size = Join-Keys $look.sizeStart $look.sizeKeys $look.sizeEnd
    $color = Join-Keys $look.colorStart $look.colorKeys $look.colorEnd
    $out = [Collections.Generic.List[string]]::new()
    $out.Add("# MealKit particle effect. Edit it in MkFx or the editor's [Feedback] panel.")
    foreach ($c in $comments) { $out.Add($c) }
    $out.Add("@format effect 2")
    $out.Add("")
    $out.Add("emitter main")
    $inserted = $false
    foreach ($f in $fields) {
        if (-not $inserted -and $f -match '^  (softness|softDepth|spin) ') { $inserted = $true; Add-Look $out $size $color }
        $out.Add($f)
    }
    if (-not $inserted) { Add-Look $out $size $color }
    if ($look.additive -ne "true" -and $look.additive -ne "1") { $out.Add("  blend alpha") }
    Write-Out $path $out
    Done $assets $path @($path)
}

function Add-Look($out, [string]$size, [string]$color) {
    if ($size -ne "0 0.25, 1 0.05") { $out.Add("  size $size") }
    if ($color -ne "0 #FFDC8C, 1 #FF501400") { $out.Add("  color $color") }
}

$roots = @(Join-Path $Project "assets")
$modules = Join-Path $Project "modules"
if (Test-Path $modules) { foreach ($m in Get-ChildItem $modules -Directory) { $roots += Join-Path $m.FullName "assets" } }
foreach ($a in $roots) { if (Test-Path $a) { Convert-Assets $a } }
Write-Host "convert_formats: $script:converted file(s) converted$(if ($DryRun) { ' (dry run)' })"
exit 0
