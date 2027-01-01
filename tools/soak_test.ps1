# Long play sessions without windows: looks for memory that keeps growing and for players drifting apart.
# For each game: one solo match (with the shadow simulation) and one multiplayer match, both with bot input, as fast as they run.
#   pwsh -NoProfile -File tools/soak_test.ps1                         10 minutes of play per match, the three samples: about a minute
#   pwsh -NoProfile -File tools/soak_test.ps1 -Minutes 240            four hours of play per match: about 20 minutes
#   ... -Exe <project>/build/<os>/Headless/bin/<name>_headless        your own game (several with commas)
#   ... -Lag 80 -Jitter 20 -Loss 2                                    the multiplayer match over a slow network (closer to real time, so far slower)
# A process fails when its memory in the last quarter of the run is more than -LimitKB above the second quarter: a match may still grow
# its pools at first, then it has to stay level. PASS also needs the same state hash from every player and no desync.
# Logs and memory samples (soak_<game>_*.txt, *.mem.txt in KB) go to <build folder>/soak_test.
param(
    [double]$Minutes = 10,
    [string[]]$Exe = @(),
    [string]$Config = "Headless",
    [ValidateRange(2, 8)][int]$Players = 2,
    [int]$TickRate = 30, # of the project (simulation.tickRate): only turns -Minutes into ticks
    [int]$Port = 27350,
    [int]$LimitKB = 512,
    [int]$Lag = 0,
    [int]$Jitter = 0,
    [double]$Loss = 0
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "build_dirs.ps1")
$root = Split-Path -Parent $PSScriptRoot
$suffix = if ($IsWindows -or $PSVersionTable.PSVersion.Major -lt 6) { ".exe" } else { "" }
if (-not $Exe.Count) { $Exe = @("sandbox", "coop", "racing" | ForEach-Object { Join-Path (Get-BuildBin $root $Config) "${_}_headless$suffix" }) }
foreach ($e in $Exe) { if (-not (Test-Path $e)) { Write-Host "Build first: $e not found (tools/build.ps1 -Project . -Config $Config)" -ForegroundColor Red; exit 1 } }
$ticks = [int]($Minutes * 60 * $TickRate)

# What the process alone holds. Linux has no such number in .NET (PrivateMemorySize64 is address space there)
function Get-MemoryKB($process) {
    $process.Refresh()
    if ($process.HasExited) { return 0 }
    return [long]($(if ($suffix) { $process.PrivateMemorySize64 } else { $process.WorkingSet64 }) / 1KB)
}
function Average($values) { return ($values | Measure-Object -Average).Average }

$failed = 0
foreach ($path in $Exe) {
    $exePath = (Resolve-Path $path).Path
    $game = [IO.Path]::GetFileNameWithoutExtension($exePath) -replace "_headless$", ""
    $build = Get-BuildFolderOf $exePath
    if (-not $build) { $build = Split-Path -Parent (Split-Path -Parent $exePath) }
    $logDir = Join-Path $build "soak_test"
    New-Item -ItemType Directory -Force $logDir | Out-Null
    $common = "--headless --bot --threads 1 --exit-tick $ticks"
    $network = if ($Lag -or $Jitter -or $Loss) { " --net-lag $Lag --net-jitter $Jitter --net-loss $Loss" } else { "" }
    $runs = @(@{ Name = "solo"; Args = "$common --seed 7 --shadow" }, @{ Name = "host"; Args = "$common$network --host $Port --local --players $Players --auto-start $Players --seed 12345" })
    for ($i = 2; $i -le $Players; $i++) { $runs += @{ Name = "player$i"; Args = "$common$network --join 127.0.0.1:$Port" } }
    Write-Host "== $game`: $Minutes minutes of play ($ticks ticks), solo and $Players players" -ForegroundColor Cyan
    foreach ($r in $runs) {
        $r.Log = Join-Path $logDir "soak_${game}_$($r.Name)"
        $r.Memory = [Collections.Generic.List[long]]::new()
        $r.Process = Start-Process -FilePath $exePath -PassThru -NoNewWindow -ArgumentList $r.Args -RedirectStandardOutput "$($r.Log).txt" -RedirectStandardError "$($r.Log)_err.txt"
        $null = $r.Process.Handle # keeps ExitCode readable after the exit
        if ($r.Name -eq "host") { Start-Sleep -Milliseconds 500 }
    }
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $limitSeconds = 120 + $Minutes * 60 * 3 # three times real time: something hangs
    try {
        while (@($runs | Where-Object { -not $_.Process.HasExited }).Count) {
            foreach ($r in $runs) { $kb = Get-MemoryKB $r.Process; if ($kb -gt 0) { $r.Memory.Add($kb) } }
            if ($watch.Elapsed.TotalSeconds -gt $limitSeconds) { Write-Host "  timed out after $([int]$limitSeconds) s" -ForegroundColor Red; break }
            Start-Sleep -Milliseconds 100
        }
    } finally { foreach ($r in $runs) { if (-not $r.Process.HasExited) { $r.Process.Kill() } } }

    $finals = @()
    foreach ($r in $runs) {
        $r.Process.WaitForExit()
        $r.Memory | Set-Content "$($r.Log).mem.txt"
        $final = Select-String -Path "$($r.Log).txt" -Pattern "^FINAL" | Select-Object -Last 1
        if ($r.Name -ne "solo") { $finals += if ($final) { $final.Line } else { "(no FINAL line)" } }
        $problem = if ($r.Process.ExitCode -ne 0) { "exit code $($r.Process.ExitCode)" } elseif (-not $final) { "no FINAL line" } else { "" }
        $n = $r.Memory.Count
        $quarter = [int][Math]::Floor($n / 4)
        $growth = 0
        if ($quarter -lt 3) { $problem += " too short to judge memory ($n samples): more -Minutes" }
        else {
            $growth = (Average $r.Memory.GetRange($n - $quarter, $quarter)) - (Average $r.Memory.GetRange($quarter, $quarter))
            if ($growth -gt $LimitKB) { $problem += " memory keeps growing" }
        }
        # Half of the run lies between the middles of the two quarters
        Write-Host ("  {0,-8} {1,8:n1} MB at the end, {2,7:n0} KB more than early on ({3:n1} bytes/tick)  {4}" -f $r.Name, $(if ($n) { $r.Memory[$n - 1] / 1024 } else { 0 }), $growth, ($growth * 1024 / ($ticks / 2)),
            $(if ($problem) { "FAIL: $($problem.Trim())" } else { "ok" })) -ForegroundColor $(if ($problem) { "Red" } else { "Gray" })
        if ($problem) { $failed++ }
    }
    $same = @($finals | Sort-Object -Unique)
    if ($same.Count -eq 1 -and $same[0] -match "desync=0") { Write-Host "  players  the same state after $ticks ticks" }
    else { $failed++; Write-Host "  players  FAIL: $($finals -join ' | ')" -ForegroundColor Red }
}
if ($failed) { Write-Host "FAIL: $failed problem(s)" -ForegroundColor Red; exit 1 }
Write-Host "PASS" -ForegroundColor Green
exit 0
