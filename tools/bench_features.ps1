# What each opt-in rendering feature costs on this machine: runs the sample's --benchmark with the feature off and on, alternating, and prints the median difference.
#   pwsh -NoProfile -File tools/bench_features.ps1 [-Sample sandbox] [-Config Release] [-Seconds 8] [-Rounds 3] [-Only taa,dof] [-Out report.txt]
# Each feature is a few lines appended to the sample's mealkit.project (restored afterwards, even on a failure or Ctrl+C). The sandbox's camera is nearly still and the arena has
# one point light, so a feature that depends on motion (motion blur) or many lights (local light shadows, fog glow) shows less than a game would: read the numbers as a floor.
# The machine's own noise is about 0.05 to 0.5 ms: raise -Rounds before trusting a difference under 0.1 ms. Run it alone (nothing else heavy), after building the engine
# (tools/build.ps1 or .claude/scripts/mk-build.ps1). -Levels measures the quality levels instead: every feature on, then --quality 2, 1 and 0 (Renderer::setQualityLevel). The same table is the "cost" column of docs/ROADMAP.md "Shading techniques".
param(
    [string]$Sample = "sandbox",
    [string]$Config = "Release",
    [int]$Seconds = 8,
    [int]$Rounds = 3,
    [switch]$Levels,
    [string[]]$Only = @(),
    [string]$Out = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "build_dirs.ps1")

# name = lines for mealkit.project (project settings, game/ProjectSettings.h)
$features = [ordered]@{
    "sun soft shadows" = "shadowSunSoftness 1.5"
    "local light shadows" = "shadowLocalSlots 6"
    "ssao"             = "ambientOcclusion true"
    "gtao"             = "ambientOcclusion true`nambientOcclusionGtao true"
    "contact shadows"  = "contactShadows true"
    "light shafts"     = "lightShafts true"
    "edge outline"     = "edgeOutline true"
    "taa"              = "taa true"
    "depth of field"   = "depthOfField true`ndepthOfFieldFocus 10"
    "motion blur"      = "motionBlur true"
    "volumetric fog"   = "volumetricFog true`nvolumetricFogDensity 0.03"
    "probe gi (2/frame)" = "probeGi true"
    "probe gi (16/frame)" = "probeGi true`nprobeGiPerFrame 16"
}
$all = ($features.Values | ForEach-Object { $_ }) -join "`n"
$features["all of the above"] = $all
if ($Only.Count -gt 0) {
    $keep = [ordered]@{}
    foreach ($k in $features.Keys) { if ($Only | Where-Object { $k -like "*$_*" }) { $keep[$k] = $features[$k] } }
    $features = $keep
}
if ($features.Count -eq 0) { throw "no feature matches -Only" }
if ($Levels) { $features = [ordered]@{ "all on, High (2)" = $all; "all on, Medium (1)" = $all; "all on, Low (0)" = $all } }

$exe = Join-Path (Join-Path (Get-BuildDir $root $Config) "bin") $(if ($MealKitBuildOs -eq "windows") { "$Sample.exe" } else { $Sample })
if (-not (Test-Path $exe)) { throw "$exe not found: build the engine first" }
$project = Join-Path $root "samples/$Sample/mealkit.project"
if (-not (Test-Path $project)) { throw "$project not found (tools/sample.ps1 sync)" }
$original = [IO.File]::ReadAllText($project)
$work = Join-Path ([IO.Path]::GetTempPath()) ("mk_bench_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
New-Item -ItemType Directory -Path $work | Out-Null

function Invoke-Bench([string]$extra, [int]$quality = -1) {
    [IO.File]::WriteAllText($project, $original.TrimEnd() + "`n" + $extra + "`n")
    $report = Join-Path $work "benchmark.txt"
    Remove-Item $report -ErrorAction SilentlyContinue
    Push-Location $work
    try {
        $qualityArgs = if ($quality -ge 0) { @("--quality", "$quality") } else { @() }
        & $exe --benchmark $Seconds --benchmark-out $report --hidden --no-focus @qualityArgs *> $null
    } finally { Pop-Location }
    if (-not (Test-Path $report)) { throw "no benchmark.txt: the run failed" }
    $m = [regex]::Match([IO.File]::ReadAllText($report), "frame\s+([0-9.]+) ms avg")
    if (-not $m.Success) { throw "benchmark.txt has no frame line" }
    return [double]::Parse($m.Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture)
}
function Get-Median([double[]]$v) { $s = $v | Sort-Object; return $s[[int][Math]::Floor($s.Count / 2)] }

$off = @{}; $on = @{}
foreach ($k in $features.Keys) { $off[$k] = @(); $on[$k] = @() }
try {
    for ($r = 1; $r -le $Rounds; $r++) {
        foreach ($k in $features.Keys) {
            $level = if ($Levels) { [int]$k.Substring($k.IndexOf("(") + 1, 1) } else { -1 }
            $off[$k] += Invoke-Bench ""
            $on[$k] += Invoke-Bench $features[$k] $level
            Write-Host ("round {0}/{1} {2}: off {3:N2} on {4:N2}" -f $r, $Rounds, $k, $off[$k][-1], $on[$k][-1])
        }
    }
} finally {
    [IO.File]::WriteAllText($project, $original)
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}

$lines = @()
$lines += "Opt-in feature cost: $Sample --benchmark $Seconds, $Config, $Rounds alternating rounds, medians (ms per frame, frame time not GPU time)"
$lines += ("{0,-22} {1,8} {2,8} {3,8}" -f "feature", "off", "on", "cost")
foreach ($k in $features.Keys) {
    $a = Get-Median $off[$k]; $b = Get-Median $on[$k]
    $lines += ("{0,-22} {1,8:N2} {2,8:N2} {3,8:+0.00;-0.00}" -f $k, $a, $b, ($b - $a))
}
$lines | ForEach-Object { Write-Host $_ }
if ($Out) { $lines | Set-Content -Path $Out -Encoding utf8 }
