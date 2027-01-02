# Runs the CI tests of tools/ci_test.ps1 on an Android device over adb: unit tests, fixed input replays and scenarios of the
# AndroidHeadless build (build.ps1 AndroidHeadless). mp_test isn't run (it starts several processes on this computer).
#   pwsh tools/android_test.ps1 [-Name android-arm64] [-Out build/ci/<Name>] [-Serial <adb serial>] [-NoPush] [-AnySamples]
# The exes look for files under MEALKIT_DEVICE_ROOT (cmake/toolchains/android-ndk.cmake, /data/local/tmp/mealkit), so the engine
# folder's test data and the samples are pushed there at the same relative paths. Results have the ci_test.ps1 layout
# (detmath-bits.txt, <sample>-<recording>.hashes.txt) so tools/ci_compare.ps1 can compare them with desktop builds.
# adb: $env:ANDROID_HOME/platform-tools, ~/.local/share/MealKit/tools/android-sdk/platform-tools or PATH.
param(
    [string]$Name = "android-arm64",
    [string]$Out = "",
    [string]$Serial = "",
    [string]$DeviceRoot = "/data/local/tmp/mealkit",
    [switch]$NoPush, # files are already on the device (only the exes are pushed again)
    [switch]$AnySamples # run with samples/ as it is, even when it differs from samples.lock
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "build_dirs.ps1")
. (Join-Path $PSScriptRoot "assert_samples.ps1")
if (-not $AnySamples) { Assert-Samples }

$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { Join-Path $HOME ".local/share/MealKit/tools/android-sdk" }
$adb = Join-Path $sdk "platform-tools/adb"
if (-not (Test-Path $adb)) { $adb = (Get-Command adb -ErrorAction SilentlyContinue | Select-Object -First 1).Source }
if (-not $adb) { Write-Host "adb not found (Android SDK platform-tools)" -ForegroundColor Red; exit 1 }
$adbArgs = if ($Serial) { @("-s", $Serial) } else { @() }
function Adb([string[]]$arguments) {
    $output = & $adb @adbArgs @arguments 2>&1 | ForEach-Object { "$_" }
    return ,@($output)
}
# Runs a command on the device (HOME: the shell's own, /, can't be written to); the exit code is printed last by the shell, since old adb versions don't return it
function Run-Device([string]$command, [string]$log) {
    $output = Adb @("shell", "export HOME=$DeviceRoot/home; cd $DeviceRoot/bin && $command; echo __exit=`$?")
    $code = 1
    $last = $output | Where-Object { $_ -match '^__exit=(\d+)' } | Select-Object -Last 1
    if ($last -and $last -match '^__exit=(\d+)') { $code = [int]$Matches[1] }
    $output | Where-Object { $_ -notmatch '^__exit=' } | Out-File -Encoding utf8 $log
    return $code
}

$state = (Adb @("get-state")) -join ""
if ($state -ne "device") { Write-Host "no Android device ready over adb ($state)" -ForegroundColor Red; exit 1 }
$model = ((Adb @("shell", "getprop ro.product.model")) -join "").Trim()
$release = ((Adb @("shell", "getprop ro.build.version.release")) -join "").Trim()
$soc = ((Adb @("shell", "getprop ro.soc.model")) -join "").Trim()
Write-Host "device: $model, Android $release, $soc"

$bin = Get-BuildBin $root "AndroidHeadless"
if (-not (Test-Path (Join-Path $bin "mealkit_tests"))) { Write-Host "no AndroidHeadless build in $bin (build.ps1 AndroidHeadless)" -ForegroundColor Red; exit 1 }
if ($Out -eq "") { $Out = Join-Path $root "build/ci/$Name" }
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path

# --- Push: exes always, data unless -NoPush (the paths the tests and headless exes read, relative to the engine folder)
$samples = @(Get-ChildItem (Join-Path $root "samples") -Directory | Where-Object { Test-Path (Join-Path $_.FullName "mealkit.project") })
if (-not $NoPush) {
    Adb @("shell", "rm -rf $DeviceRoot && mkdir -p $DeviceRoot/bin $DeviceRoot/samples $DeviceRoot/engine/tests $DeviceRoot/templates/empty/assets $DeviceRoot/templates/shared/assets $DeviceRoot/home $DeviceRoot/tools/blender-addon/mealkit $DeviceRoot/build/check") | Out-Null
    $pushes = @(
        @("engine/tests/data", "engine/tests/data"),
        @("templates/empty/assets/ui", "templates/empty/assets/ui"),
        @("templates/shared/assets/models", "templates/shared/assets/models"),
        @("tools/blender-addon/mealkit/schema.json", "tools/blender-addon/mealkit/schema.json"))
    foreach ($s in $samples) {
        Adb @("shell", "mkdir -p $DeviceRoot/samples/$($s.Name)") | Out-Null
        # Everything but art sources and build/export output
        foreach ($item in Get-ChildItem $s.FullName | Where-Object { $_.Name -notin @("art", "build", "export") }) {
            $pushes += , @("samples/$($s.Name)/$($item.Name)", "samples/$($s.Name)/$($item.Name)")
        }
    }
    foreach ($p in $pushes) {
        $src = Join-Path $root $p[0]
        if (-not (Test-Path $src)) { continue }
        $dst = "$DeviceRoot/$($p[1])"
        if ((Get-Item $src).PSIsContainer) { $dst = $dst.Substring(0, $dst.LastIndexOf("/")) } # adb push <dir> <parent>
        $output = Adb @("push", $src, $dst)
        if ($LASTEXITCODE -ne 0) { Write-Host "adb push $src failed: $output" -ForegroundColor Red; exit 1 }
    }
}
foreach ($exe in Get-ChildItem $bin -File) {
    $output = Adb @("push", $exe.FullName, "$DeviceRoot/bin/")
    if ($LASTEXITCODE -ne 0) { Write-Host "adb push $($exe.Name) failed: $output" -ForegroundColor Red; exit 1 }
}
Adb @("shell", "chmod 755 $DeviceRoot/bin/*") | Out-Null

$failed = @()
$ErrorActionPreference = "Continue"

# --- Unit tests + detmath-bits
$log = Join-Path $Out "unit-tests.log"
$code = Run-Device "./mealkit_tests" $log
$bits = Select-String -Path $log -Pattern "^detmath-bits (\w+)" | Select-Object -First 1
if ($code -ne 0 -or -not $bits) {
    $failed += "unit tests (exit $code)"
    Get-Content $log | Select-String -Pattern "FAIL|failed" | Select-Object -First 20 | ForEach-Object { Write-Host "  $_" }
} else {
    $bits.Matches[0].Groups[1].Value | Out-File -Encoding ascii -NoNewline (Join-Path $Out "detmath-bits.txt")
    Write-Host "unit tests: PASS, detmath-bits $($bits.Matches[0].Groups[1].Value)"
}

foreach ($s in $samples) {
    $sample = $s.Name
    if (-not (Test-Path (Join-Path $bin "${sample}_headless"))) { continue }
    # --- Fixed input replays (REPLAY ok against the hashes in the recording, plus a hash log for ci_compare.ps1)
    foreach ($rec in Get-ChildItem (Join-Path $s.FullName "replays") -Filter *.rec -ErrorAction SilentlyContinue | Sort-Object Name) {
        $id = "$sample-$($rec.BaseName)"
        $deviceHashes = "$DeviceRoot/build/check/$id.hashes.txt"
        $log = Join-Path $Out "$id.replay.log"
        $code = Run-Device "./${sample}_headless --replay-inputs $DeviceRoot/samples/$sample/replays/$($rec.Name) --hash-log $deviceHashes" $log
        Adb @("pull", $deviceHashes, (Join-Path $Out "$id.hashes.txt")) | Out-Null
        $line = Select-String -Path $log -Pattern "^REPLAY " | Select-Object -Last 1
        $text = if ($line) { $line.Line } else { "(no REPLAY line)" }
        Write-Host "replay ${id}: $text"
        if ($code -ne 0 -or -not ($text -match "^REPLAY ok")) { $failed += "replay $id ($text)" }
    }
    # --- Scenario tests
    foreach ($file in Get-ChildItem (Join-Path $s.FullName "tests") -Filter *.scenario -ErrorAction SilentlyContinue | Sort-Object Name) {
        $id = "$sample-$($file.BaseName)"
        $log = Join-Path $Out "$id.scenario.log"
        $code = Run-Device "./${sample}_headless --test $DeviceRoot/samples/$sample/tests/$($file.Name)" $log
        $line = Select-String -Path $log -Pattern "^SCENARIO (ok|FAIL) .* (checks|failed)=" | Select-Object -Last 1
        $text = if ($line) { $line.Line } else { "(no SCENARIO line)" }
        Write-Host "scenario ${id}: $text"
        if ($code -ne 0 -or -not ($text -match "^SCENARIO ok")) { $failed += "scenario $id ($text)" }
    }
}

if ($failed.Count -gt 0) {
    Write-Host "Android test $Name FAILED: $($failed -join '; ')" -ForegroundColor Red
    exit 1
}
Write-Host "Android test $Name PASS ($model)" -ForegroundColor Green
exit 0
