# CI tests (one build): unit tests, fixed input recording replay, headless mp_test. Runs on Windows PowerShell 5.1 and pwsh 7 (Linux/macOS).
#   pwsh tools/ci_test.ps1 -Config Headless -Name linux-clang (or -Bin <folder with the exes>) [-Out ci-out/linux-clang] [-NoHeadless]
# Results (-Out folder, uploaded as artifacts by CI):
#   detmath-bits.txt          the "detmath-bits <hash>" line of mealkit_tests (must be the same on all builds)
#   <sample>-<recording>.hashes.txt   per-tick hashes from replaying samples/*/replays/*.rec (must be the same on all OSes/CPUs/compilers)
#   *.log                     output of each run
# Comparison between builds is tools/ci_compare.ps1. Exit code 1 if anything fails.
param(
    [string]$Bin = "",
    [string]$Config = "", # instead of -Bin: the bin folder of build/<os>/<Config> (tools/build_dirs.ps1)
    [Parameter(Mandatory = $true)][string]$Name,
    [string]$Out = "",
    [switch]$NoHeadless, # Editor build: no headless target (unit tests only)
    [string]$UnitAreas = "" # only the unit tests of these areas ("net,physics"), "none" = no unit tests (tools/prepush.ps1); default: all
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "build_dirs.ps1")
. (Join-Path $PSScriptRoot "assert_samples.ps1")
Assert-Samples # samples/ must be what samples.lock pins (tools\sample.ps1 sync)
if (-not $Bin) {
    if (-not $Config) { Write-Error "Give -Bin or -Config"; exit 1 }
    $Bin = Get-BuildBin $root $Config
}
$exeSuffix = if ($env:OS -eq "Windows_NT") { ".exe" } else { "" }
$Bin = (Resolve-Path $Bin).Path
if ($Out -eq "") { $Out = Join-Path $root "build/ci/$Name" }
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$failed = @()
$ErrorActionPreference = "Continue" # from here, failures are collected and reported at the end

function Run-Exe([string]$exe, [string[]]$arguments, [string]$log) {
    $output = & $exe @arguments 2>&1
    $code = $LASTEXITCODE
    $output | ForEach-Object { "$_" } | Out-File -Encoding utf8 $log
    return $code
}

# --- Unit tests + detmath-bits
$tests = Join-Path $Bin "mealkit_tests$exeSuffix"
$log = Join-Path $Out "unit-tests.log"
# Redirected to files and killed after 10 minutes: a hung test then shows the last ones that ran instead of holding the job
$errLog = "$log.err"
$unitArgs = @{}
if ($UnitAreas) { $unitArgs.ArgumentList = @("--only", $UnitAreas) } # no area is called "none"
$proc = Start-Process -FilePath $tests @unitArgs -NoNewWindow -PassThru -RedirectStandardOutput $log -RedirectStandardError $errLog
$null = $proc.Handle # keeps ExitCode readable on Windows PowerShell 5.1
if ($proc.WaitForExit(600000)) { $code = $proc.ExitCode }
else {
    $proc.Kill()
    $code = "timeout"
    Write-Host "unit tests hung; last lines of the output:"
    Get-Content $log, $errLog -Tail 40 | Write-Host
}
$bits = Select-String -Path $log -Pattern "^detmath-bits (\w+)" | Select-Object -First 1
if ($code -eq 0 -and $UnitAreas) { Write-Host "unit tests: PASS ($UnitAreas)" } # the detmath-bits line belongs to the area core
elseif ($code -ne 0 -or -not $bits) {
    $failed += "unit tests (exit $code)"
    # The job log is all there is without the artifacts: what failed, and where a crash stopped
    if ($code -ne "timeout") {
        Get-Content $log, $errLog | Where-Object { $_ -match "^\s*FAIL|check failed|assert" } | Select-Object -First 40 | Write-Host
        Write-Host "last lines of the output:"
        Get-Content $log -Tail 15 | Write-Host
        Get-Content $errLog -Tail 15 | Write-Host
        if (-not (Get-Item $log).Length) { # nothing arrived in the file: once more through a pipe
            Write-Host "no output in the file (exit $code); again through a pipe:"
            $again = Run-Exe $tests @() "$log.pipe.txt"
            Write-Host "exit $again"
            Get-Content "$log.pipe.txt" | Where-Object { $_ -match "FAIL|check failed|assert" } | Select-Object -First 40 | Write-Host
            Get-Content "$log.pipe.txt" -Tail 15 | Write-Host
        }
    }
} else {
    $bits.Matches[0].Groups[1].Value | Out-File -Encoding ascii -NoNewline (Join-Path $Out "detmath-bits.txt")
    Write-Host "unit tests: PASS, detmath-bits $($bits.Matches[0].Groups[1].Value)"
}

if (-not $NoHeadless) {
    # --- Fixed input recording replay: compare with the per-tick hashes in the recording (REPLAY ok), and keep a hash log to compare with other builds
    $replays = Get-ChildItem -Path (Join-Path $root "samples") -Recurse -Filter *.rec |
        Where-Object { $_.Directory.Name -eq "replays" } | Sort-Object FullName
    if ($replays.Count -eq 0) { $failed += "no samples/*/replays/*.rec" }
    foreach ($rec in $replays) {
        $sample = $rec.Directory.Parent.Name
        $headless = Join-Path $Bin "${sample}_headless$exeSuffix"
        $id = "$sample-$($rec.BaseName)"
        $hashes = Join-Path $Out "$id.hashes.txt"
        $log = Join-Path $Out "$id.replay.log"
        $code = Run-Exe $headless @("--replay-inputs", $rec.FullName, "--hash-log", $hashes) $log
        $line = Select-String -Path $log -Pattern "^REPLAY " | Select-Object -Last 1
        $text = if ($line) { $line.Line } else { "(no REPLAY line)" }
        Write-Host "replay ${id}: $text"
        if ($code -ne 0 -or -not ($text -match "^REPLAY ok")) { $failed += "replay $id ($text)" }
    }

    # --- Scenario tests (samples/*/tests/*.scenario): state checks on the headless World
    $scenarios = Get-ChildItem -Path (Join-Path $root "samples") -Recurse -Filter *.scenario |
        Where-Object { $_.Directory.Name -eq "tests" } | Sort-Object FullName
    foreach ($file in $scenarios) {
        $sample = $file.Directory.Parent.Name
        $headless = Join-Path $Bin "${sample}_headless$exeSuffix"
        $id = "$sample-$($file.BaseName)"
        $log = Join-Path $Out "$id.scenario.log"
        $code = Run-Exe $headless @("--test", $file.FullName) $log
        $line = Select-String -Path $log -Pattern "^SCENARIO (ok|FAIL) .* (checks|failed)=" | Select-Object -Last 1
        $text = if ($line) { $line.Line } else { "(no SCENARIO line)" }
        Write-Host "scenario ${id}: $text"
        if ($code -ne 0 -or -not ($text -match "^SCENARIO ok")) { $failed += "scenario $id ($text)" }
    }

    # --- Navigation meshes (samples/*/assets/navmesh): baking again on this machine must give the committed bytes
    $navMeshes = Get-ChildItem -Path (Join-Path $root "samples") -Recurse -Filter *.navmesh | Sort-Object FullName
    foreach ($file in $navMeshes) {
        $project = $file.Directory.Parent.Parent
        $headless = Join-Path $Bin "$($project.Name)_headless$exeSuffix"
        $id = "$($project.Name)-$($file.BaseName)"
        $log = Join-Path $Out "$id.navmesh.log"
        $code = Run-Exe $headless @("--check-navmesh", "--scene", (Join-Path $project.FullName "assets/scenes/$($file.BaseName).scene")) $log
        $line = Select-String -Path $log -Pattern "^NAVMESH " | Select-Object -Last 1
        $text = if ($line) { $line.Line } else { "(no NAVMESH line)" }
        Write-Host "navmesh ${id}: $text"
        if ($code -ne 0) { $failed += "navmesh $id ($text)" }
        # MkRender bakes with the engine's own program when the game isn't built: the same bytes for a game with the templates' rules
        $baker = Join-Path $Bin "mealkit_navbake$exeSuffix"
        if (-not (Test-Path $baker)) { continue }
        $code = Run-Exe $baker @("--check", "--project", $project.FullName, "--scene", "assets/scenes/$($file.BaseName).scene") $log
        Write-Host "navmesh ${id} without the game: $(if ($code -eq 0) { "same bytes" } else { "DIFFERENT" })"
        if ($code -ne 0) { $failed += "navmesh $id without the game" }
    }

    # --- Code-free tasks: what a designer does by editing data, checked with the exe as built
    $log = Join-Path $Out "codefree.log"
    $output = & (Join-Path $PSScriptRoot "codefree_test.ps1") -Exe (Join-Path $Bin "sandbox_headless$exeSuffix") -Out (Join-Path $Out "codefree") *>&1 |
        ForEach-Object { "$_" }
    $code = $LASTEXITCODE
    $output | Out-File -Encoding utf8 $log
    $output | ForEach-Object { Write-Host "  $_" }
    if ($code -ne 0) { $failed += "code-free tasks" }

    # --- Headless mp_test: host 1 + clients 3 within this runner, with different physics thread counts
    $mpExe = Join-Path $Bin "sandbox_headless$exeSuffix"
    $log = Join-Path $Out "mp_test.log"
    # mp_test writes with Write-Host, so all streams (*>&1) are captured
    $output = & (Join-Path $PSScriptRoot "mp_test.ps1") -Clients 3 -Ticks 900 -Headless -Exe $mpExe *>&1 |
        ForEach-Object { "$_" }
    $code = $LASTEXITCODE
    $output | Out-File -Encoding utf8 $log
    $output | ForEach-Object { Write-Host "  $_" }
    if ($code -ne 0 -or @($output -match "^PASS").Count -eq 0) {
        $failed += "mp_test -Headless"
        # On failure, keep each peer's output (mp_test log folder: <build>/mp_test)
        $mpLogs = Join-Path (Get-BuildFolderOf (Join-Path $Bin "x")) "mp_test"
        if (Test-Path $mpLogs) {
            Copy-Item (Join-Path $mpLogs "*") $Out -ErrorAction SilentlyContinue
            foreach ($f in Get-ChildItem $mpLogs -File | Sort-Object Name) {
                Write-Host "----- $($f.Name) (last 15 lines)"
                Get-Content $f.FullName -Tail 15 | ForEach-Object { Write-Host "  $_" }
            }
        }
    }
}

if ($failed.Count -gt 0) {
    Write-Host "CI test $Name FAILED: $($failed -join '; ')" -ForegroundColor Red
    exit 1
}
Write-Host "CI test $Name PASS" -ForegroundColor Green
exit 0
