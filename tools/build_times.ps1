# Measures what a programmer waits for: the build after one edited file, for typical files (docs/CHANGELOG.md "Build times").
#   powershell -ExecutionPolicy Bypass -File tools\build_times.ps1 [-Config Editor] [-Out build\times.txt] [-FirstOnly]
# Builds once (the "first build" row: a full build when the tree is new), then adds a line to one file at a time, times the build and puts the
# file back. Run it with nothing else busy and the editor closed. -FirstOnly stops after the first build. -List only shows the files.
# -Only: some of the files, by the label in the list (part of it). Under each time: the build steps that took longest (from .ninja_log).
# -BuildScript: another script with -Project and -Config (default tools\build.ps1).
param(
    [string]$Config = "Editor",
    [string]$Out = "",
    [string]$BuildScript = "",
    [string[]]$Only = @(),
    [switch]$FirstOnly,
    [switch]$List
)
$ErrorActionPreference = "Stop"
$engine = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if (-not $BuildScript) { $BuildScript = Join-Path $PSScriptRoot "build.ps1" }
$files = @(
    @("game sim .cpp", "samples/sandbox/sim/Pawns.cpp"),
    @("game view .cpp", "samples/sandbox/view/Hud.cpp"),
    @("game header", "samples/sandbox/sim/World.h"),
    @("editor .cpp", "editor/src/mealkit/editor/panels/CompositionPage.cpp"),
    @("engine module .cpp", "modules/scene/src/mealkit/scene/Scene.cpp"),
    @("engine module header", "modules/scene/include/mealkit/scene/Scene.h"),
    @("core header", "engine/core/core/include/mealkit/core/SystemRegistry.h"),
    @("core header, most used", "engine/core/core/include/mealkit/core/Reflect.h")
)
foreach ($f in $files) { if (-not (Test-Path (Join-Path $engine $f[1]))) { throw "$($f[1]) is missing: update the list in tools\build_times.ps1" } }
if ($List) { $files | ForEach-Object { Write-Host ("{0,-24} {1}" -f $_[0], $_[1]) }; exit 0 }

if ($Only.Count) { $files = @($files | Where-Object { $label = $_[0]; @($Only | Where-Object { $label -like "*$_*" }).Count }) }
. (Join-Path $PSScriptRoot "build_dirs.ps1")
$ninjaLog = Join-Path (Get-NewBuildDir $engine $Config) ".ninja_log"

$shell = (Get-Process -Id $PID).Path # the same PowerShell (5.1 or 7)
$rows = New-Object Collections.Generic.List[string]
function Measure-Build([string]$label) {
    $before = if (Test-Path $ninjaLog) { @(Get-Content $ninjaLog).Count } else { 0 }
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $output = & $shell -NoProfile -ExecutionPolicy Bypass -File $BuildScript -Project $engine -Config $Config
    $code = $LASTEXITCODE
    $watch.Stop()
    if ($code -ne 0) { $output | Select-Object -Last 40 | ForEach-Object { Write-Host $_ }; throw "the build failed ($label)" }
    if (-not $label) { return }
    $compiles = @($output | Where-Object { $_ -match '^\[\d+/\d+\] Building C' }).Count
    $row = "{0,-24} {1,7:0.0} s  {2,4} compiles" -f $label, $watch.Elapsed.TotalSeconds, $compiles
    $rows.Add($row)
    Write-Host $row
    if (Test-Path $ninjaLog) { # start, end (ms), time stamp, output, hash. Ninja may rewrite the log shorter: then nothing is shown
        $steps = @(Get-Content $ninjaLog | Select-Object -Skip $before | ForEach-Object { $f = $_ -split "`t"; if ($f.Count -ge 4) { [pscustomobject]@{ Seconds = ([long]$f[1] - [long]$f[0]) / 1000; Name = $f[3] } } })
        foreach ($step in ($steps | Sort-Object Seconds -Descending | Select-Object -First 6)) {
            if ($step.Seconds -lt 1) { continue }
            $line = "    {0,7:0.0} s  {1}" -f $step.Seconds, $step.Name
            $rows.Add($line)
            Write-Host $line
        }
    }
}

Measure-Build "first build"
if (-not $FirstOnly) {
    Measure-Build "no change"
    $n = Get-Random -Minimum 100000 -Maximum 999999 # a new line every run, so a compiler cache can't answer from the last one
    foreach ($f in $files) {
        $path = Join-Path $engine $f[1]
        $bytes = [IO.File]::ReadAllBytes($path)
        try {
            $n++
            [IO.File]::AppendAllText($path, "`n[[maybe_unused]] static const int kBuildTimes$n = $n;`n")
            Measure-Build $f[0]
        } finally {
            [IO.File]::WriteAllBytes($path, $bytes)
        }
        Measure-Build "" # back to the original, not timed
    }
}
if ($Out) {
    $target = if ([IO.Path]::IsPathRooted($Out)) { $Out } else { Join-Path $engine $Out }
    New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null
    [IO.File]::WriteAllLines($target, $rows)
}
