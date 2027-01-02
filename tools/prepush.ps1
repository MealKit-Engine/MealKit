# What to run on Linux before every push, in the engine and in every suite repository: the build and the tests CI runs, in a few minutes
# instead of a CI round. Most faults CI finds show here already (docs/DECISIONS.md 2026-12-28 "CI speed").
#   pwsh -NoProfile -File tools/prepush.ps1                      the engine
#   pwsh -NoProfile -File <MealKit>/tools/prepush.ps1 -Repo .    a suite repository (MkKit, MkAudio, MkUI, MkRender, MkFx, MkQA, MkManager, MealKit-Contract, MealKit-MCP)
#   ... -Windows    also builds for Windows with clang-cl and runs the tests under Wine (tools/prepush_setup.sh installs both). For changes to
#                   files, threads, processes, windows or text. It isn't MSVC: CI still decides
#   ... -All        every test. Without it: the tests of what changed since main (tools/changed_areas.ps1, in a tool tools/affected_tests.py)
#   ... -BuildOnly  compiles and stops
#   ... -Force      builds even when only text changed
# Text-only changes (*.md, docs/) build nothing, as in CI. Uses ccache when it is installed, and what other machines compiled (tools/build_cache.sh). Build trees: <repo>/build/prepush*, the engine's own.
param(
    [string]$Repo = "",
    [switch]$Windows,
    [switch]$All,
    [switch]$BuildOnly,
    [switch]$Force
)
$ErrorActionPreference = "Stop"
$env:POWERSHELL_TELEMETRY_OPTOUT = "1"
$engine = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$repoDir = if ($Repo) { (Resolve-Path $Repo).Path.TrimEnd("/") } else { $engine }
if (-not $IsLinux) { Write-Host "prepush.ps1 runs on Linux. On Windows: tools\check.ps1 -Changed (engine), build.bat and ctest (tools)"; exit 1 }

$script:results = @()
function Step([string]$name, [scriptblock]$body) {
    Write-Host "== $name" -ForegroundColor Cyan
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $global:LASTEXITCODE = 0
    & $body | Out-Host
    $ok = $LASTEXITCODE -eq 0
    $script:results += [pscustomobject]@{ Name = $name; Ok = $ok; Seconds = [int]$watch.Elapsed.TotalSeconds }
    return $ok
}
function Finish {
    Write-Host ""
    foreach ($r in $script:results) { Write-Host ("{0}  {1} ({2} s)" -f $(if ($r.Ok) { "PASS" } else { "FAIL" }), $r.Name, $r.Seconds) -ForegroundColor $(if ($r.Ok) { "Green" } else { "Red" }) }
    exit $(if (@($script:results | Where-Object { -not $_.Ok }).Count) { 1 } else { 0 })
}

# Changed since main, committed or not
$base = & git -C $repoDir merge-base HEAD origin/main 2>$null
if (-not $base) { $base = "HEAD" }
$changed = @(& git -C $repoDir diff --name-only $base) + @(& git -C $repoDir ls-files --others --exclude-standard) | Where-Object { $_ }
if (-not $Force -and $changed.Count -gt 0 -and @($changed | Where-Object { $_ -notmatch '\.md$|^docs/' }).Count -eq 0) {
    Write-Host "Only text changed: nothing to build (-Force builds anyway)"
    exit 0
}

$toolchain = Join-Path $engine "cmake/toolchains/windows-clang-cl.cmake"
$wine = Join-Path $PSScriptRoot "windows-wine.sh"
if ($Windows -and -not (Get-Command wine -ErrorAction SilentlyContinue)) { Write-Host "No Wine: run tools/prepush_setup.sh first"; exit 1 }
$launcher = @()
if (Get-Command ccache -ErrorAction SilentlyContinue) { $launcher = @("-DCMAKE_C_COMPILER_LAUNCHER=ccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache") }

if ($repoDir -eq $engine) {
    [void](Step "samples" { & "$PSScriptRoot/sample.ps1" sync })
    foreach ($check in "check_strings", "check_translate", "check_platform", "check_modules", "check_avatar_notices") { [void](Step $check { & pwsh -NoProfile -File "$PSScriptRoot/$check.ps1" }) }
    [void](Step "gen_notices -Check" { & pwsh -NoProfile -File "$PSScriptRoot/gen_notices.ps1" -Check })
    if (-not (Step "build (headless, tests)" { & pwsh -NoProfile -Command "& '$engine/build.ps1' Headless -Target sandbox_headless, coop_headless, racing_headless, mealkit_tests, mealkit_layoutcheck, mealkit_navbake; exit `$LASTEXITCODE" })) { Finish }
    # Export refuses a sample with files in the wrong folder, and only CI builds exports
    [void](Step "check_layout (samples)" {
        $bad = 0
        foreach ($p in Get-ChildItem "$engine/samples/*/mealkit.project") { & pwsh -NoProfile -File "$PSScriptRoot/check_layout.ps1" -Project $p.DirectoryName; if ($LASTEXITCODE -ne 0) { $bad = 1 } }
        $global:LASTEXITCODE = $bad
    })
    $testArgs = @("-Config", "Headless", "-Name", "prepush", "-Out", "$engine/build/prepush")
    $title = "tests, replays, multiplayer"
    if ($BuildOnly) { $title = "" }
    elseif (-not $All) {
        . (Join-Path $PSScriptRoot "changed_areas.ps1")
        $need = Get-ChangedChecks $engine $changed
        $areas = if ($null -eq $need.UnitAreas) { "all areas" } elseif ($need.UnitAreas.Count) { $need.UnitAreas -join "," } else { "" }
        $det = $need.Groups -contains "det" # replays, scenarios, multiplayer
        $title = (@($(if ($areas) { "tests ($areas)" }), $(if ($det) { "replays, multiplayer" })) | Where-Object { $_ }) -join ", "
        if ($areas -ne "all areas") { $testArgs += @("-UnitAreas", $(if ($areas) { $areas } else { "none" })) }
        if (-not $det) { $testArgs += "-NoHeadless" }
        Write-Host $(if ($title) { "Tests of what changed: $title (-All runs every test)" } else { "No test belongs to what changed (-All runs every test)" })
    }
    if ($title) { [void](Step $title { & pwsh -NoProfile -File "$PSScriptRoot/ci_test.ps1" @testArgs }) }
    if ($Windows) {
        $build = "$engine/build/windows/prepush"
        $env:MEALKIT_HOST_TOOLS = "$engine/build/linux/Headless/tools"
        $ok = Step "Windows build (clang-cl, unit tests)" {
            & cmake -S $engine -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMEALKIT_FORCE_HEADLESS_ONLY=ON -DMEALKIT_LTO=OFF "-DCMAKE_TOOLCHAIN_FILE=$toolchain" @launcher
            if ($LASTEXITCODE -eq 0) { & cmake --build $build --target mealkit_tests }
        }
        # Areas Wine can't run: script (WAMR gives VirtualProtect no place for the old protection, which stops Wine), net (net_encryption fails)
        $wineAreas = @(Get-ChildItem "$engine/engine", "$engine/modules" -Recurse -Filter *Tests.cpp | Select-String -Pattern '^TEST_CASE\((\w+),' |
            ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique | Where-Object { $_ -notin "script", "net" })
        if ($areas -and $areas -ne "all areas") { $wineAreas = @($wineAreas | Where-Object { $_ -in $need.UnitAreas }) }
        if ($ok -and -not $BuildOnly -and $wineAreas.Count) { [void](Step "Windows unit tests (Wine)" { & $wine "$build/bin/mealkit_tests.exe" --only ($wineAreas -join ",") > "$build/tests.log" 2>&1; $code = $LASTEXITCODE; Select-String -Path "$build/tests.log" -Pattern "^FAIL|^ran" | ForEach-Object { $_.Line }; $global:LASTEXITCODE = $code }) }
    }
    Finish
}

if (Test-Path "$repoDir/server.mjs") { # MealKit-MCP
    [void](Step "tests" { Push-Location $repoDir; & node --test test/bridge.test.mjs; Pop-Location })
    Finish
}
if (-not (Test-Path "$repoDir/CMakeLists.txt")) { Write-Host "Nothing to build in $repoDir"; exit 0 }

$options = @()
if ((Split-Path -Leaf $repoDir) -eq "MkRender") {
    # The DXC the engine's build downloads (cmake/Dxc.cmake)
    $dxc = Get-ChildItem "$HOME/.local/share/MealKit/tools/dxc-*/bin/dxc" -ErrorAction SilentlyContinue | Select-Object -Last 1
    if (-not $dxc) { Write-Host "No DXC: build the engine once (pwsh build.ps1 Release), it downloads the pinned one"; exit 1 }
    $options += "-DMKRENDER_DXC=$($dxc.FullName)"
}
function Build-Tool([string]$title, [string]$build, [string[]]$extra) {
    return Step $title {
        & bash "$PSScriptRoot/build_cache.sh" restore
        & cmake -S $repoDir -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release @launcher @options @extra
        if ($LASTEXITCODE -eq 0) { & cmake --build $build }
        $code = $LASTEXITCODE
        & bash "$PSScriptRoot/build_cache.sh" auto
        $global:LASTEXITCODE = $code
    }
}
$linux = @()
if ($options) { $linux += "-DMKRHI_BACKEND=Vulkan" } # MkRender's default is DX12
if (-not $env:CC) { $linux += @("-DCMAKE_C_COMPILER=clang", "-DCMAKE_CXX_COMPILER=clang++") }
# The tests of a build tree: those a changed file can affect, all with -All
function Test-Tool([string]$title, [string]$build, [string[]]$extra) {
    if ($BuildOnly) { return }
    $pick = @()
    if (-not $All) {
        $names = $changed | & python3 "$PSScriptRoot/affected_tests.py" $build $repoDir # says why on stderr
        if ($LASTEXITCODE -eq 0 -and $names -eq "none") { return }
        if ($LASTEXITCODE -eq 0 -and $names -ne "all") { $pick = @("--tests-regex", $names) }
    }
    [void](Step $title { & ctest --test-dir $build --output-on-failure @pick @extra })
}
if (Build-Tool "build" "$repoDir/build/prepush" $linux) { Test-Tool "tests" "$repoDir/build/prepush" @() }
if (-not $BuildOnly -and (Test-Path "$repoDir/penpot-plugin/package.json")) {
    [void](Step "Penpot plugin" { Push-Location "$repoDir/penpot-plugin"; & npm ci --no-fund --no-audit; if ($LASTEXITCODE -eq 0) { & npm test }; if ($LASTEXITCODE -eq 0) { & npm run check }; Pop-Location })
}
if ($Windows -and (Build-Tool "Windows build (clang-cl)" "$repoDir/build/prepush-windows" @("-DCMAKE_TOOLCHAIN_FILE=$toolchain", "-DCMAKE_CROSSCOMPILING_EMULATOR=$wine"))) {
    # Wine has no Korean font, which is what mkkit_font_tests looks for, and no PowerShell, which MkManager's install script tests run
    Test-Tool "Windows tests (Wine)" "$repoDir/build/prepush-windows" @("--exclude-regex", "^(mkkit_font_tests|mkmanager_install.*_test)$")
}
Finish
