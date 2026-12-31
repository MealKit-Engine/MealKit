# MealKit engine verification: prints PASS/FAIL and elapsed time per item, exit code 1 if any fail.
#   powershell -ExecutionPolicy Bypass -File tools\check.ps1            everything (about 5 minutes; only when the user asks for it)
#   ... -Changed           only the groups matching modified files (git working tree, and since that commit with -Base <commit>). The default, also before committing
#   ... -Quick             build + unit tests + determinism tests only
#   ... -Only det,render   only those groups ($allGroups below)
#   ... -DryRun            only shows the groups it would pick and stops (with -Changed)
#   ... -UpdatePerf        rewrites the performance baseline (engine\tests\perf\baseline.txt) with this PC's --benchmark numbers (run on the measuring PC)
#   ... -UpdateGolden      replaces the graphics regression test reference images (engine\tests\golden) with this run's images (when images were changed on purpose)
# Groups: static (check scripts) unit (unit tests) det (determinism/multiplayer) game (game window) tools (tool connections) render (graphics/Vulkan)
#       editor (editor play/hot reload) project (new project/upgrade) export (shipping build)
# Unless it's a full check, the determinism group is skipped when the "determinism key" (simulation version + content the simulation reads) matches the last pass
# (build\check-state\det.key). If the key changed, it runs regardless of the chosen groups.
# Logs and screenshots: build\check\  (<number>-<name>.log per item)
# Close any running editor first (mealkit.dll gets rebuilt).
param(
    [switch]$Quick,
    [switch]$Changed,
    [string]$Base = "",
    [string[]]$Only = @(),
    [switch]$UpdateGolden,
    [switch]$UpdatePerf,
    [switch]$DryRun
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "build_dirs.ps1")
. (Join-Path $PSScriptRoot "assert_samples.ps1")
Assert-Samples # samples/ must be what samples.lock pins (tools\sample.ps1 sync)
$out = Join-Path $root "build\check"
# Reference samples are projects in samples\<name> (their own mealkit.project and assets\); sandbox is the one most checks run
$sandbox = Join-Path $root "samples\sandbox"
$coop = Join-Path $root "samples\coop" # co-op third person sample: its own determinism, capture, editor play and export checks
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Force
$stateDir = Join-Path $root "build\check-state"
$detKeyFile = Join-Path $stateDir "det.key"

$allGroups = @("static", "unit", "det", "game", "tools", "render", "editor", "project", "export")

# Groups that run when an engine folder (engine/core/<module> or modules/<module>) is modified. core/platform (and folders not in the table) run everything except export.
# Unit tests run only the area with the same name (TEST_CASE(area, ...)). "det!" = the determinism group regardless of the determinism key
$folderGroups = @{
    jobs = "unit det game editor render"; net = "unit det game editor"; physics = "unit det game editor"; sim = "unit det game editor"; data = "unit det game editor"
    scene = "unit det game editor render"; asset = "unit det game render"; game = "unit det! game editor project"
    live = "unit game tools"; loc = "unit game editor"; input = "unit game editor"; settings = "unit game"; ui = "unit game tools editor"
    rhi = "unit game render"; render = "unit game render"; online = "game"; debug = "game editor"; audio = "game"; feedback = "game editor"
    editor = "editor tools render"
}
# Path rules (first match from the top). Values: group name, "folder:<engine folder>", "unit-all", "det!", "full" (everything except export), "" = no checks
$pathRules = @(
    @('^docs/[^/]+\.md$', 'static'), @('\.md$', 'static'), @('^docs/', ''), @('^\.github/', ''), @('^\.claude/', ''), @('^\.git(ignore|attributes)$', ''),
    @('^samples/[^/]+/art/ui/preview/', 'tools'), @('^samples/[^/]+/art/', ''),
    @('^engine/public_headers\.txt$', 'static'), @('^(engine/core|modules)/[^/]+/module\.txt$', 'static'), @('^(?:engine/core|modules)/([^/]+)/', 'folder:$1'), @('^editor/module\.txt$', 'static'), @('^editor/', 'folder:editor'), @('^third_party/mkui/', 'folder:ui'), @('^third_party/mkfx/', 'folder:feedback'), @('^third_party/mkrender/', 'folder:render'),
    @('^engine/tests/golden/', 'render'), @('^engine/tests/perf/', 'game'), @('^engine/tests/', 'unit-all'),
    @('^engine/tools/SimCheck', 'editor project'), @('^engine/tools/ImageCompare', 'render tools'), @('^engine/tools/', 'game'), @('^engine/res/', 'editor'),
    @('^third_party/mkaudio/', 'folder:audio'), @('^third_party/mkkit/', 'static editor'), @('^third_party/', 'full'),
    @('^samples/[^/]+/(sim|replays|tests)/', 'det! static game editor'), @('^samples/sandbox/app/(Flow|Screens)', 'static game editor project'),
    @('^samples/[^/]+/assets/sounds', 'folder:audio'), @('^samples/[^/]+/assets/ui/', 'folder:ui project'),
    @('^samples/[^/]+/assets/strings/', 'folder:loc project'),
    @('^samples/[^/]+/assets/(game\.tuning|scenes/|models/|tables/)', 'det game editor render'),
    @('^samples/[^/]+/mealkit\.project$', 'det game editor'),
    @('^samples/[^/]+/(view|app|modules)/', 'static game editor'), @('^samples/', 'game editor'),
    @('^samples\.lock$', 'det! static game tools render editor project folder:audio folder:ui folder:loc'), # a new sample version: what a change under samples/ runs together
    @('^templates/', 'static project'),
    @('^(VERSION$|tools/(new|upgrade|rename)_project|tools/project_common|tools/module\.ps1$)', 'project'),
    @('^tools/blender-addon/', 'tools'),
    @('^tools/(mp_test|record_replay|ci_|desync_diff)', 'det!'), @('^tools/(live_probe|compare_images)', 'game render tools'),
    @('^tools/(check_|gen_notices|assert_samples|sample\.ps1|lock_repo)', 'static'), @('^tools/(check\.ps1$|prepush|changelog\.ps1$|windows-wine\.sh$)', ''), @('^tools/update_mkaudio', 'folder:audio'), @('^tools/update_mkrender', 'folder:render'),
    @('^(cmake/|CMakeLists\.txt$|engine/CMakeLists\.txt$|build\.bat$|editor\.bat$|tools/build_project)', 'full')
)

# Chosen groups: $groups[name] = $true, $unitAreas = $null (all) or a list of areas, $detForced = determinism regardless of the key
$groups = @{}
$unitAreas = $null
$detForced = $false
function Add-All { $allGroups | Where-Object { $_ -ne "export" } | ForEach-Object { $script:groups[$_] = $true } }
if ($Only.Count -gt 0) {
    $mode = "only"
    foreach ($g in ($Only -join ",").Split(",")) {
        if ($allGroups -notcontains $g) { Write-Host "unknown group '$g' (groups: $($allGroups -join ', '))" -ForegroundColor Red; exit 1 }
        $groups[$g] = $true
    }
    $detForced = [bool]$groups["det"]
} elseif ($Changed) {
    $mode = "changed"
    $files = @()
    if ($Base) { $files += @(& git -C $root diff --name-only $Base) }
    $files += @(& git -C $root status --porcelain --untracked-files=all | ForEach-Object { ($_.Substring(3) -replace '^.* -> ', '').Trim('"') })
    $files = @($files | Where-Object { $_ } | Sort-Object -Unique)
    $areas = @{}
    $allUnit = $false
    foreach ($f in $files) {
        $tokens = $null
        foreach ($rule in $pathRules) {
            $m = [regex]::Match($f, $rule[0])
            if ($m.Success) { $tokens = $m.Result($rule[1]); break }
        }
        if ($null -eq $tokens) { Write-Host "  $f -> full (no rule in check.ps1)" -ForegroundColor Yellow; $tokens = "full" }
        foreach ($t in $tokens.Split(" ", [StringSplitOptions]::RemoveEmptyEntries)) {
            if ($t -eq "full") { Add-All; $allUnit = $true; $detForced = $true }
            elseif ($t -eq "unit-all") { $groups["unit"] = $true; $allUnit = $true }
            elseif ($t -eq "det!") { $groups["det"] = $true; $detForced = $true }
            elseif ($t.StartsWith("folder:")) {
                $folder = $t.Substring(7)
                if (-not $folderGroups.ContainsKey($folder)) { Add-All; $allUnit = $true } # core, platform
                else {
                    foreach ($g in $folderGroups[$folder].Split(" ")) {
                        if ($g -eq "det!") { $groups["det"] = $true; $detForced = $true } else { $groups[$g] = $true }
                    }
                    $areas[$folder] = $true
                }
            } else { $groups[$t] = $true }
        }
    }
    # Only areas that have unit tests (first argument of TEST_CASE in engine/tests/Tests.cpp)
    $testAreas = @(Select-String -Path (Join-Path $root "engine\tests\Tests.cpp") -Pattern '^TEST_CASE\((\w+),' | ForEach-Object { $_.Matches[0].Groups[1].Value })
    if ($groups["unit"] -and -not $allUnit) { $unitAreas = @($areas.Keys | Where-Object { $testAreas -contains $_ } | Sort-Object) }
    if ($groups.Count -gt 0) { $groups["static"] = $true }
    Write-Host ("changed: {0} file(s)" -f $files.Count)
} elseif ($Quick) {
    $mode = "quick"
    foreach ($g in "static", "unit", "det") { $groups[$g] = $true }
} else {
    $mode = "full"
    foreach ($g in $allGroups) { $groups[$g] = $true }
    $detForced = $true
}
if ($groups["unit"] -and $null -ne $unitAreas -and $unitAreas.Count -eq 0) { $groups.Remove("unit") }
if ($UpdatePerf) { $groups["game"] = $true }
function Selected([string]$group) { return [bool]$groups[$group] }
$needRelease = (Selected "unit") -or (Selected "det") -or (Selected "game") -or (Selected "project") -or (Selected "export")
$needEditor = (Selected "unit") -or (Selected "tools") -or (Selected "render") -or (Selected "editor")

$onWindows = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
$exeExt = if ($onWindows) { ".exe" } else { "" }
$ps = (Get-Process -Id $PID).Path # the same PowerShell (5.1, or pwsh on Linux)
# The checks build what they run, so always the build/<os>/<Config> trees (never an old build/<Config> one)
$releaseDir = Get-NewBuildDir $root "Release"
$release = Join-Path $releaseDir "bin"
$editorDir = Get-NewBuildDir $root "Editor"
$editorBin = Join-Path $editorDir "bin"
$game = Join-Path $release "sandbox$exeExt"
$headless = Join-Path $release "sandbox_headless$exeExt"
$coopGame = Join-Path $release "coop$exeExt"
$editor = Join-Path $editorBin "MkEditor$exeExt"
$imageCompare = Join-Path (Split-Path -Parent $editorBin) "tools/mealkit_imagecompare$exeExt" # engine/tools/ImageCompare.cpp (Editor build)
# MkRender (its checkout in the workspace): build/<os>/bin (DX12 on Windows, Vulkan on Linux), the Windows Vulkan build in build/windows-vulkan/bin
. "$PSScriptRoot/workspace_repo.ps1"
$mkRenderRoot = Get-WorkspaceRepo (Split-Path $root -Parent) "MkRender"
$mkRenderBin = "build/$MealKitBuildOs/bin"
$results = @()
$step = 0

# One item: PASS if $body returns $true. Output goes to a log file.
# Every group runs on Windows and Linux. Items that need DX12 return "SKIP: ..." on Linux, where the Editor build is Vulkan (build.ps1)
function Invoke-Check([string]$group, [string]$name, [scriptblock]$body) {
    if (-not (Selected $group)) { return }
    $script:step++
    $log = Join-Path $out ("{0:D2}-{1}.log" -f $script:step, ($name -replace '[^A-Za-z0-9]+', '-'))
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $ok = $false
    $detail = ""
    try {
        $r = & $body $log
        if ($r -is [array]) { $r = $r[-1] }
        # "SKIP: reason" = can't be done on this PC, "WARN: reason" = worth a look (neither is a failure)
        if ($r -is [string]) { $detail = $r; $ok = $r.StartsWith("SKIP") -or $r.StartsWith("WARN") }
        else { $ok = [bool]$r }
    } catch {
        $detail = $_.Exception.Message
        Add-Content -Path $log -Value $detail
    }
    $watch.Stop()
    $status = if ($detail.StartsWith("SKIP")) { "SKIP" } elseif ($detail.StartsWith("WARN")) { "WARN" } elseif ($ok) { "PASS" } else { "FAIL" }
    $color = if ($status -eq "SKIP" -or $status -eq "WARN") { "Yellow" } elseif ($ok) { "Green" } else { "Red" }
    Write-Host ("{0,-4} {1,-34} {2,7:N1}s  {3}" -f $status, $name, $watch.Elapsed.TotalSeconds, $detail) -ForegroundColor $color
    $script:results += [pscustomobject]@{ Group = $group; Name = $name; Ok = $ok; Skipped = ($status -eq "SKIP"); Warned = ($status -eq "WARN"); Seconds = $watch.Elapsed.TotalSeconds; Log = $log }
}

# Runs a program and logs stdout/stderr (cmd sends them to the file directly). Returns the exit code.
function Run([string]$log, [string]$exe, [string]$arguments) {
    if ($onWindows) { & cmd.exe /d /s /c "`"`"$exe`" $arguments > `"$log`" 2>&1`"" }
    else { & /bin/sh -c "`"$exe`" $arguments > `"$log`" 2>&1" }
    return $LASTEXITCODE
}

function Build([string]$log, [string]$kind) {
    # Linux: the shared build script (every configuration but Headless is the X11 front end with Vulkan)
    if ($onWindows) { $code = Run $log "$root/build.bat" $kind }
    else { $code = Run $log $ps "-NoProfile -File `"$root/tools/build.ps1`" -Project `"$root`" -Config $(if ($kind) { $kind } else { 'Release' })" }
    return $code -eq 0 -and (Select-String -Path $log -Pattern "Build OK|Export OK" -Quiet)
}

function Has([string]$log, [string]$pattern) { return [bool](Select-String -Path $log -Pattern $pattern -Quiet) }

$picked = @($allGroups | Where-Object { Selected $_ })
$unitText = if ((Selected "unit") -and $null -ne $unitAreas) { " (unit: $($unitAreas -join ','))" } else { "" }
Write-Host "MealKit check ($mode): $(if ($picked.Count) { $picked -join ' ' } else { 'nothing to check' })$unitText - logs in $out"
if ($picked.Count -eq 0) { exit 0 }
if ($DryRun) {
    if ((Selected "det") -and -not $detForced) { Write-Host "det runs only if the simulation key changed since the last pass" }
    exit 0
}
$groups["build-release"] = $needRelease
$groups["build-editor"] = $needEditor

# Determinism key: the Release build's simulation version (cmake/BuildInfo.cmake writes it into mealkit_build_info.cpp, hash of sources touching the simulation) + content the simulation reads
function Get-DetKey {
    $parts = @()
    foreach ($h in @(Get-ChildItem (Join-Path $releaseDir "samples") -Recurse -Filter mealkit_build_info.cpp -ErrorAction SilentlyContinue | Sort-Object FullName)) {
        $parts += "$($h.Directory.Name) " + (Select-String -Path $h.FullName -Pattern "SIM_VERSION (\w+)").Matches[0].Groups[1].Value
    }
    if ($parts.Count -eq 0) { return "" }
    $content = @()
    foreach ($sample in @(Get-ChildItem (Join-Path $root "samples") -Directory)) {
        $content += @(@("mealkit.project", "assets/game.tuning") | ForEach-Object { Join-Path $sample.FullName $_ } | Where-Object { Test-Path $_ })
        $content += @(Get-ChildItem (Join-Path $sample.FullName "assets") -Recurse -File -Include *.scene, *.glb, *.gltf, *.table, *.compose, *.dialogue, *.quest -ErrorAction SilentlyContinue | ForEach-Object FullName)
    }
    $content += @(Get-ChildItem (Join-Path $root "samples") -Recurse -File -Filter *.rec | ForEach-Object FullName)
    $content += @(Get-ChildItem (Join-Path $root "samples") -Recurse -File -Filter *.scenario | ForEach-Object FullName)
    foreach ($f in ($content | Sort-Object)) { $parts += $f.Substring($root.Length + 1) + " " + (Get-FileHash $f -Algorithm SHA256).Hash }
    $sha = [Security.Cryptography.SHA256]::Create()
    return [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($parts -join "`n"))).Replace("-", "").Substring(0, 16)
}

Invoke-Check build-editor "Editor build" { param($log) Build $log "Editor" }
Invoke-Check build-release "Release build" { param($log) Build $log "" }
$unitArgs = if ($null -ne $unitAreas) { "--only $($unitAreas -join ',')" } else { "" }
$releaseUnitLog = ""
Invoke-Check unit "Unit tests (Release)" { param($log) $script:releaseUnitLog = $log; (Run $log "$release/mealkit_tests$exeExt" $unitArgs) -eq 0 }
Invoke-Check unit "Unit tests (Editor) + DetMath bits" {
    param($log)
    if ((Run $log "$editorBin/mealkit_tests$exeExt" $unitArgs) -ne 0) { return $false }
    # detmath-bits is printed by the det_math (core area) test. Not compared if excluded by --only
    $a = @((Select-String -Path $log -Pattern "^detmath-bits (\w+)").Matches)
    $b = if ($releaseUnitLog) { @((Select-String -Path $releaseUnitLog -Pattern "^detmath-bits (\w+)").Matches) } else { @() }
    if ($a.Count -gt 0 -and $b.Count -gt 0 -and $a[0].Groups[1].Value -ne $b[0].Groups[1].Value) {
        return "Release $($b[0].Groups[1].Value) != Editor $($a[0].Groups[1].Value)"
    }
    return $true
}
Invoke-Check static "Editor strings (ko.txt)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_strings.ps1" 2>&1
    $output | Out-File -Encoding utf8 $log
    return $LASTEXITCODE -eq 0
}
Invoke-Check static "Project layout + notices" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_layout.ps1" 2>&1
    $code = $LASTEXITCODE
    $output += & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/gen_notices.ps1" -Check 2>&1
    $output | Out-File -Encoding utf8 $log
    return $code -eq 0 -and $LASTEXITCODE -eq 0
}
# API.txt (agent API index, tools/gen_api_index.py) matches the headers of the kernel folders and vendored modules
Invoke-Check static "API index (API.txt)" {
    param($log)
    $py = if ($onWindows) { "python" } else { "python3" }
    if (-not (Get-Command $py -ErrorAction SilentlyContinue)) { return "SKIP: $py not on PATH" }
    $output = & $py "$PSScriptRoot/gen_api_index.py" --check 2>&1
    $output | Out-File -Encoding utf8 $log
    return $LASTEXITCODE -eq 0
}
# The vendored MkKit is exactly its tag (third_party/mkkit/MANIFEST.txt; change MkKit, tag, tools/update_mkkit.ps1)
Invoke-Check static "MkKit copy" {
    param($log)
    return (Run $log "cmake" "-DMKKIT_DIR=`"$root/third_party/mkkit`" -P `"$root/third_party/mkkit/cmake/CheckVendor.cmake`"") -eq 0
}
# Paths in present-state docs exist, modules.lock matches the module docs, workspace notes are indexed in the right folder (tools/check_docs.ps1)
Invoke-Check static "Docs match the code (paths, modules, notes)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_docs.ps1" 2>&1
    $output | Out-File -Encoding utf8 $log
    return $LASTEXITCODE -eq 0
}
Invoke-Check static "Platform layer (OS APIs)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_platform.ps1" 2>&1
    $output | Out-File -Encoding utf8 $log
    return $LASTEXITCODE -eq 0
}
Invoke-Check static "Engine modules (manifests and includes)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_modules.ps1" 2>&1
    $output | Out-File -Encoding utf8 $log
    return $LASTEXITCODE -eq 0
}
# Game code (samples, templates, source modules) includes only engine\public_headers.txt (the headers v1.x keeps source compatible)
Invoke-Check static "Public headers (game code)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_public_headers.ps1" 2>&1
    $output | Out-File -Encoding utf8 $log
    return $LASTEXITCODE -eq 0
}
# Game code takes services GameContext already holds from the context, not services::get<T>() (docs/DECISIONS.md 2026-11-25)
Invoke-Check static "Context access (game code)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_context_access.ps1" 2>&1
    $output | Out-File -Encoding utf8 $log
    return $LASTEXITCODE -eq 0
}
# Tool suite runtimes (third_party/mkaudio = separate repo MkAudio) don't use engine headers/macros
Invoke-Check static "Engine libs (no engine headers)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_libs.ps1" 2>&1
    $output | Out-File -Encoding utf8 $log
    return $LASTEXITCODE -eq 0
}
# Determinism group: always for full checks, -Only det, or when modified files require it ("det!"); otherwise only when the key changed. If the key changed, it runs even if not chosen
$detKey = if ($needRelease) { Get-DetKey } else { "" }
$savedKey = if (Test-Path $detKeyFile) { (Get-Content $detKeyFile -Raw).Trim() } else { "" }
if ($detKey -and -not $detForced) {
    if ($detKey -eq $savedKey) {
        if (Selected "det") { Write-Host "SKIP determinism group: simulation key $detKey unchanged since the last pass" -ForegroundColor Yellow }
        $groups["det"] = $false
    } elseif (-not (Selected "det")) {
        Write-Host "simulation key changed ($(if ($savedKey) { $savedKey } else { 'none' }) -> $detKey): adding the determinism group" -ForegroundColor Yellow
        $groups["det"] = $true
    }
}

Invoke-Check det "Determinism (mp_test 1+3, 900 ticks)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/mp_test.ps1" -Clients 3 -Ticks 900 2>&1
    $output | Out-File -Encoding utf8 $log
    return ($output -match "^PASS").Count -gt 0
}

# Co-op sample: active ragdolls, chasers on the nav grid, terrain heightfield (headless 1+3, 1800 ticks = past the first catches and revives)
Invoke-Check det "Determinism coop (mp_test 1+3 headless, 1800 ticks)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/mp_test.ps1" -Exe $coopGame -Clients 3 -Ticks 1800 -Headless 2>&1
    $output | Out-File -Encoding utf8 $log
    return ($output -match "^PASS").Count -gt 0
}

# Headless: the same determinism tests without a window + replaying the input recording with another executable (sandbox.exe --headless) to check per-tick hashes match
Invoke-Check det "Headless (mp_test, record + replay)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/mp_test.ps1" -Clients 3 -Ticks 900 -Headless 2>&1
    $output | Out-File -Encoding utf8 $log
    if (($output -match "^PASS").Count -eq 0) { return "mp_test -Headless failed" }
    $rec = Join-Path $out "headless.rec"
    Run "$log.record" $headless "--seed 7 --exit-tick 900 --record-inputs `"$rec`" --hash-log `"$out/headless-hashes.txt`"" | Out-Null
    $code = Run "$log.replay" $game "--headless --replay-inputs `"$rec`" --hash-log `"$out/replay-hashes.txt`""
    if ($code -ne 0 -or -not (Has "$log.replay" "^REPLAY ok")) { return "replay failed" }
    if ((Get-FileHash "$out/headless-hashes.txt").Hash -ne (Get-FileHash "$out/replay-hashes.txt").Hash) { return "hash logs differ" }
    return $true
}

# Desync diagnostics: when one client deliberately diverges, does everyone detect the desync, and does the dump comparison pinpoint that tick (headless 1+1)
Invoke-Check det "Desync dumps + desync_diff" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/mp_test.ps1" -Clients 1 -Ticks 400 -Headless -DesyncTest 200 2>&1
    $output | Out-File -Encoding utf8 $log
    return ($output -match "^PASS").Count -gt 0
}

# Late join/reconnect: do someone who left and rejoined with the same name and someone newly joining mid-match keep the same hash to the end (headless 1+2+1)
Invoke-Check det "Late join + rejoin (mp_test -LateJoin)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/mp_test.ps1" -Clients 2 -Ticks 3000 -Headless -LateJoin 2>&1
    $output | Out-File -Encoding utf8 $log
    return ($output -match "^PASS: 4 peers").Count -gt 0
}

# Host migration: when the host leaves normally (Handoff) and the successor also crashes, do the remaining two clients keep the same hash to the end (headless 1+3)
Invoke-Check det "Host migration (mp_test -HostLeave)" {
    param($log)
    $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/mp_test.ps1" -Clients 3 -Ticks 3000 -Headless -HostLeave 2>&1
    $output | Out-File -Encoding utf8 $log
    return ($output -match "^PASS: 2 peers").Count -gt 0
}

# Whether the repo's fixed input recordings (samples/*/replays/*.rec, replayed on all OSes by CI) match the current code.
# If simulation results were changed on purpose, regenerate the recordings (docs repo "Engine development > Testing").
Invoke-Check det "Committed replays (samples/*/replays)" {
    param($log)
    $recs = @(Get-ChildItem -Path (Join-Path $root "samples") -Recurse -Filter *.rec | Where-Object { $_.Directory.Name -eq "replays" })
    if ($recs.Count -eq 0) { return "no recordings" }
    foreach ($rec in $recs) {
        $exe = Join-Path $release "$($rec.Directory.Parent.Name)_headless$exeExt"
        $code = Run "$log.$($rec.BaseName)" $exe "--replay-inputs `"$($rec.FullName)`""
        if ($code -ne 0 -or -not (Has "$log.$($rec.BaseName)" "^REPLAY ok")) { return "$($rec.Name) differs - re-record if intended" }
    }
    return $true
}

# --verify-job (verification server worker): an untouched recording is ok, a recording with a changed hash is a mismatch at that tick (inputs alone decide the result),
# a truncated file and a wrong-content file are rejected
Invoke-Check det "Verify job (--verify-job)" {
    param($log)
    $rec = Get-ChildItem -Path (Join-Path $root "samples") -Recurse -Filter *.rec | Where-Object { $_.Directory.Name -eq "replays" } | Select-Object -First 1
    if (-not $rec) { return "no recordings" }
    $exe = Join-Path $release "$($rec.Directory.Parent.Name)_headless$exeExt"
    $bytes = [IO.File]::ReadAllBytes($rec.FullName)
    $tampered = Join-Path $out "verify-tampered.rec"
    $copy = [byte[]]$bytes.Clone()
    $copy[$copy.Length - 1] = $copy[$copy.Length - 1] -bxor 0xFF # last byte = the final tick's recorded hash
    [IO.File]::WriteAllBytes($tampered, $copy)
    $short = Join-Path $out "verify-short.rec"
    [IO.File]::WriteAllBytes($short, [byte[]]$bytes[0..19])
    $content = Join-Path $out "verify-content.rec"
    $copy = [byte[]]$bytes.Clone()
    $copy[32] = $copy[32] -bxor 0xFF # content hash (header offset 32)
    [IO.File]::WriteAllBytes($content, $copy)
    $cases = @(
        @{ Name = "ok";       File = $rec.FullName; Code = 0; Pattern = "^VERIFY status=ok reason=none" },
        @{ Name = "mismatch"; File = $tampered;     Code = 2; Pattern = "^VERIFY status=mismatch reason=hash_mismatch .*first_mismatch=\d+" },
        @{ Name = "bad_file"; File = $short;        Code = 3; Pattern = "^VERIFY status=rejected reason=bad_file" },
        @{ Name = "content";  File = $content;      Code = 3; Pattern = "^VERIFY status=rejected reason=content_mismatch" },
        @{ Name = "too_many"; File = $rec.FullName; Code = 3; Pattern = "^VERIFY status=rejected reason=too_many_ticks"; Extra = "--verify-max-ticks 1" }
    )
    foreach ($c in $cases) {
        $code = Run "$log.$($c.Name)" $exe "--verify-job `"$($c.File)`" $($c.Extra)"
        if ($code -ne $c.Code -or -not (Has "$log.$($c.Name)" $c.Pattern)) { return "$($c.Name): exit $code, expected $($c.Code) ($($c.Pattern))" }
    }
    return $true
}

# Scenario tests (samples/*/tests/*.scenario, game/Scenario.h): game rules checked on the headless World.
# If results change on purpose: <sample>_headless --test <file> --update-expected
Invoke-Check det "Scenario tests (samples/*/tests)" {
    param($log)
    $files = @(Get-ChildItem -Path (Join-Path $root "samples") -Recurse -Filter *.scenario | Where-Object { $_.Directory.Name -eq "tests" })
    if ($files.Count -eq 0) { return "no scenarios" }
    foreach ($f in $files) {
        $exe = Join-Path $release "$($f.Directory.Parent.Name)_headless$exeExt"
        $code = Run "$log.$($f.BaseName)" $exe "--test `"$($f.FullName)`""
        if ($code -ne 0 -or -not (Has "$log.$($f.BaseName)" "^SCENARIO ok")) { return "$($f.Name) failed (see $log.$($f.BaseName))" }
    }
    return $true
}

# What a designer does by editing data only, on a copy of the sandbox's data (docs/MODULES.md "Code-free task tests")
Invoke-Check det "Code-free tasks" {
    param($log)
    & (Join-Path $PSScriptRoot "codefree_test.ps1") -Exe (Join-Path $release "sandbox_headless$exeExt") -Out "$log.data" *>&1 | ForEach-Object { "$_" } | Out-File -Encoding utf8 $log
    if (-not (Has $log "^Code-free tasks PASS")) { return "see $log" }
    return $true
}

# -Quick skips from here (the windowed 900-tick determinism items; unselected groups are skipped anyway)
if (-not $Quick) {
    Invoke-Check det "Shadow simulation + rewind" {
        param($log)
        Run $log $game "--bot --mute --seed 7 --exit-tick 900 --shadow --rewind-test --vsync 0 --size 640 360 --hash-log `"$out/window-hashes.txt`"" | Out-Null
        return (Has $log "^SHADOW ok") -and (Has $log "^REWIND ok")
    }
    Invoke-Check det "Headless = window (900 tick hashes)" {
        param($log)
        $a = Join-Path $out "headless-hashes.txt"
        $b = Join-Path $out "window-hashes.txt"
        if (-not (Test-Path $a) -or -not (Test-Path $b)) { return "hash log missing" }
        return (Get-FileHash $a).Hash -eq (Get-FileHash $b).Hash
    }
    Invoke-Check game "Game capture" {
        param($log)
        $png = Join-Path $out "game.png"
        $code = Run $log $game "--bot --mute --seed 7 --exit-tick 300 --capture `"$png`" 240"
        return $code -eq 0 -and (Test-Path $png)
    }
    Invoke-Check game "Game capture coop (shadow + rewind)" {
        param($log)
        $png = Join-Path $out "game-coop.png"
        $code = Run $log $coopGame "--bot --mute --seed 7 --exit-tick 600 --shadow --rewind-test --vsync 0 --capture `"$png`" 400"
        return $code -eq 0 -and (Test-Path $png) -and (Has $log "^SHADOW ok") -and (Has $log "^REWIND ok") -and -not (Has $log "\[(ERROR|WARN )\]")
    }
    # Performance baseline (ROADMAP "Performance baseline check"): --benchmark on the fixed bot match vs engine\tests\perf\baseline.txt.
    # Warning only (machines differ; a baseline from another GPU is not compared). -UpdatePerf rewrites it on the measuring PC
    Invoke-Check game "Performance baseline" {
        param($log)
        $report = Join-Path $out "benchmark.txt"
        $benchArgs = "--benchmark 10 --mute --benchmark-out `"$report`""
        $benchLine = 'BENCHMARK frames=\d+ avg=([\d.]+)ms p99=([\d.]+)ms worst=[\d.]+ms sim=([\d.]+)ms gpu=([\d.]+)ms mem=(\d+)MB gpumem=(\d+)MB(?: allocs=([\d.]+)/(\d+))?'
        $code = Run $log $game $benchArgs
        $m = [regex]::Match((Get-Content $log -Raw), $benchLine)
        if ($code -ne 0 -or -not $m.Success -or -not (Test-Path $report)) { return $false }
        $now = [ordered]@{ avg = [double]$m.Groups[1].Value; p99 = [double]$m.Groups[2].Value; sim = [double]$m.Groups[3].Value
            gpu = [double]$m.Groups[4].Value; mem = [double]$m.Groups[5].Value; gpumem = [double]$m.Groups[6].Value }
        # Frame allocations (ROADMAP optimization 9, core/AllocCount.h): main thread heap allocations per frame in render + UI.
        # The same on every PC, so compared even when the adapter differs; any rise over the baseline (+1 for rounding) warns. The goal is 0
        $allocs = if ($m.Groups[7].Success) { [double]$m.Groups[7].Value } else { -1 }
        $adapter = ((Select-String -Path $report -Pattern '^gpu\s+(.+?) \|').Matches[0].Groups[1].Value).Trim()
        $baseFile = Join-Path $root "engine/tests/perf/baseline.txt"
        if ($UpdatePerf) {
            New-Item -ItemType Directory -Force (Split-Path $baseFile) | Out-Null
            $lines = @("# Performance baseline for tools/check.ps1 (sandbox$exeExt --benchmark 10, fixed seed + bots). Rewrite with check.ps1 -UpdatePerf on the measuring PC",
                "# Values over baseline * (1 + tolerance %) (and over the absolute slack: 0.5 ms for times, 32 MB for memory) are warnings",
                "adapter $adapter", "tolerance 20")
            foreach ($k in $now.Keys) { $lines += "$k $($now[$k])" }
            if ($allocs -ge 0) { $lines += "allocs $allocs" }
            [IO.File]::WriteAllLines($baseFile, $lines)
            return "WARN: baseline updated ($adapter)"
        }
        if (-not (Test-Path $baseFile)) { return "WARN: no baseline (run check.ps1 -UpdatePerf on the measuring PC)" }
        $base = @{}
        foreach ($line in Get-Content $baseFile) {
            if ($line -match '^\s*(#|$)') { continue }
            $i = $line.IndexOf(" "); $base[$line.Substring(0, $i)] = $line.Substring($i + 1).Trim()
        }
        $over = @()
        if ($allocs -ge 0 -and $base.ContainsKey("allocs")) {
            $ba = [double]$base["allocs"]
            Add-Content -Path $log -Value ("perf {0,-7} {1,9} (baseline {2})" -f "allocs", $allocs, $ba)
            if ($allocs -gt $ba + 1.0) { $over += "allocs $allocs/frame > $ba (render + UI heap allocations, see benchmark.txt)" }
        }
        if ($base["adapter"] -ne $adapter) {
            if ($over.Count -gt 0) { return "WARN: $($over -join ', ')" }
            return "SKIP: baseline is from '$($base["adapter"])', this PC is '$adapter'"
        }
        $tol = [double]$base["tolerance"] / 100.0
        $limit = { param($k) $b = [double]$base[$k]; [Math]::Max($b * (1 + $tol), $b + $(if ($k -like "*mem") { 32.0 } else { 0.5 })) }
        # Times over the baseline get a second run and keep the better value: earlier groups (det) heat the PC, and on
        # integrated graphics that shows up as frame time spikes (p99). A real regression stays over in both runs
        $times = @("avg", "p99", "sim", "gpu") | Where-Object { $base.ContainsKey($_) }
        if (@($times | Where-Object { $now[$_] -gt (& $limit $_) }).Count -gt 0) {
            $first = Get-Content $log -Raw
            $code = Run $log $game $benchArgs
            $second = Get-Content $log -Raw
            Set-Content -Path $log -Value ($first + "--- a time was over the baseline: second run, times are the better of the two ---`r`n" + $second)
            $m = [regex]::Match($second, $benchLine)
            if ($code -ne 0 -or -not $m.Success) { return $false }
            $i = 1
            foreach ($k in @("avg", "p99", "sim", "gpu")) { $now[$k] = [Math]::Min($now[$k], [double]$m.Groups[$i].Value); $i++ }
        }
        foreach ($k in $now.Keys) {
            if (-not $base.ContainsKey($k)) { continue }
            $b = [double]$base[$k]
            $unit = if ($k -like "*mem") { "MB" } else { "ms" }
            Add-Content -Path $log -Value ("perf {0,-7} {1,9} (baseline {2})" -f $k, $now[$k], $b)
            if ($now[$k] -gt (& $limit $k)) { $over += "$k $($now[$k])$unit > $b$unit" }
        }
        if ($over.Count -gt 0) { return "WARN: over baseline +$($base["tolerance"])%: $($over -join ', ')" }
        return $true
    }
    # Crash report (ROADMAP "Crash reports"): crash on purpose → crash/pending/ (minidump, info, log) → the next run bundles crash/<time>.zip with replay.rec
    Invoke-Check game "Crash report" {
        param($log)
        # userFolder of the sample's mealkit.project (platform Paths: %LOCALAPPDATA%, else $XDG_DATA_HOME or ~/.local/share)
        $dataHome = if ($onWindows) { $env:LOCALAPPDATA } elseif ($env:XDG_DATA_HOME) { $env:XDG_DATA_HOME } else { Join-Path $HOME ".local/share" }
        $crashDir = Join-Path $dataHome "sandbox/crash"
        $pendingFile = if ($onWindows) { "crash.dmp" } else { "crash.txt" } # no minidump on POSIX: crash.txt names the signal
        $before = @(Get-ChildItem $crashDir -Filter *.zip -ErrorAction SilentlyContinue | ForEach-Object FullName)
        $rec = Join-Path $out "crash.rec"
        $code = Run $log $game "--bot --mute --vsync 0 --exit-tick 900 --crash-at 120 --record-inputs `"$rec`""
        if ($code -eq 0) { return "the game did not crash" }
        if (-not (Test-Path (Join-Path $crashDir "pending/$pendingFile"))) { return "no $pendingFile in crash/pending" }
        $log2 = "$log.next"
        $code = Run $log2 $game "--bot --mute --vsync 0 --exit-tick 30 --crash-at 100000"
        $new = @(Get-ChildItem $crashDir -Filter *.zip | Where-Object { $before -notcontains $_.FullName })
        $ok = $code -eq 0 -and $new.Count -eq 1 -and (Has $log2 "Crash report saved") -and -not (Test-Path (Join-Path $crashDir "pending/crash.txt"))
        $new | Remove-Item # test reports are deleted
        return $ok
    }
    # Screen flow: title → menu → solo → lobby → start → match (presses widgets by name, ends by frame count)
    # GPU capture (ROADMAP "GPU capture button and editor view modes"): if RenderDoc is present, capture one frame with --gpu-capture-at and check an .rdc appears
    Invoke-Check game "GPU capture (RenderDoc)" {
        param($log)
        if (-not (Test-Path "$env:ProgramFiles/RenderDoc/renderdoc.dll")) { return "SKIP: RenderDoc not installed" }
        $dir = Join-Path $env:LOCALAPPDATA "MealKit/gpu-captures"
        $before = @(Get-ChildItem $dir -Filter *.rdc -ErrorAction SilentlyContinue).Count
        $code = Run $log $game "--bot --mute --vsync 0 --exit-tick 120 --gpu-capture-at 30"
        $after = @(Get-ChildItem $dir -Filter *.rdc -ErrorAction SilentlyContinue)
        if ($after.Count -gt $before) { Remove-Item ($after | Sort-Object LastWriteTime | Select-Object -Last 1).FullName } # test captures are deleted
        return $code -eq 0 -and $after.Count -gt $before -and (Has $log "RenderDoc loaded")
    }
    Invoke-Check game "Game screen flow (title to match)" {
        param($log)
        $png = Join-Path $out "flow.png"
        $code = Run $log $game "--mute --frames 240 --ui-press 20:start,50:solo,90:start --capture `"$png`""
        return $code -eq 0 -and (Test-Path $png) -and (Has $log "Match 1 started") -and (Has $log "World ready") -and -not (Has $log "--ui-press: no widget")
    }
    # Live connection (contract between tools, mealkit/live/Server.h): hello + stats events using the game's build\live\ connection info; the connection info file disappears when done
    Invoke-Check game "Live connection (game)" {
        param($log)
        $hidden = if ($onWindows) { @{ WindowStyle = "Hidden" } } else { @{} } # -WindowStyle is Windows only in PowerShell 7
        $p = Start-Process -FilePath $game -ArgumentList "--bot --mute --vsync 0 --size 640 360 --exit-tick 600" -PassThru @hidden
        try {
            & $ps -NoProfile -ExecutionPolicy Bypass -File "$root/tools/live_probe.ps1" -Kind game -Wait 20 -Events 2 *> $log
            $code = $LASTEXITCODE
        } finally { $p.WaitForExit(60000) | Out-Null }
        $left = Test-Path (Join-Path $root "build/live/game-$($p.Id).json")
        return $code -eq 0 -and -not $left -and (Has $log "^event stats: ")
    }
    # Tool shortcuts (editor/Tools.h): finds manifests and recognizes tools with a different contract version
    Invoke-Check tools "Editor tool discovery (manifest)" {
        param($log)
        $dir = Join-Path $out "tools"
        Remove-Item -Recurse -Force $dir -ErrorAction SilentlyContinue
        New-Item -ItemType Directory -Force "$dir/good", "$dir/old" | Out-Null
        [IO.File]::WriteAllText("$dir/good/mealkit-tool.txt", "# MealKit tool manifest`n@format tool 1`nname Check Tool`nexe $game`nversion 1.0`nprotocol 1`nopens .table`n")
        [IO.File]::WriteAllText("$dir/old/mealkit-tool.txt", "@format tool 1`nname Old Tool`nexe old$exeExt`nprotocol 999`n")
        $code = Run $log $editor "--list-tools --tool-path `"$dir`""
        return $code -eq 0 -and (Has $log "^tool: Check Tool 1\.0 protocol 1 .*sandbox$([regex]::Escape($exeExt))$") -and (Has $log "^tool: Old Tool .*\(protocol differs\)")
    }
    # Blender add-on (ROADMAP "Blender export add-on"): runs Blender LTS without a window for check/export tests (SKIP if absent).
    # Whether the supported range schema matches the engine is checked by the asset_schema unit test
    Invoke-Check tools "Blender add-on export" {
        param($log)
        $blender = $env:MEALKIT_BLENDER
        if (-not $blender -and $onWindows) { $blender = "$env:ProgramFiles/Blender Foundation/Blender 5.2/blender$exeExt" }
        if (-not $blender) { $blender = (Get-Command blender -ErrorAction SilentlyContinue).Source } # Linux: blender on PATH (snap, distro package)
        if (-not $blender) { $blender = "blender" }
        if (-not (Test-Path $blender)) { return "SKIP: no Blender 5.2 (set MEALKIT_BLENDER)" }
        $dir = Join-Path $out "blender-addon"
        if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
        # Run (cmd /s /c) can't wrap exe paths with spaces (Program Files), so it's called directly
        $ErrorActionPreference = "Continue" # lines Blender writes to stderr aren't treated as errors
        & $blender -b --factory-startup --python "$root/tools/blender-addon/test/test_export.py" -- $dir 2>&1 | Out-File $log -Encoding utf8
        return $LASTEXITCODE -eq 0 -and (Has $log "BLENDER ADDON ok")
    }
    Invoke-Check tools "Penpot screens = engine layout" {
        param($log)
        $code = Run $log $editor "--project `"$sandbox`" --ui-check --lang en"
        return $code -eq 0 -and (Has $log "UI-CHECK .* -> ok") -and -not (Has $log "-> FAIL")
    }
    # Secondary: the board Penpot drew (art/ui/preview, half size) vs. the same screen drawn by the engine. Text rasterization/anti-aliasing differ, so it's loose
    # (pixels with channel difference over 48 at most 1%). Catches missing or badly misplaced nodes
    Invoke-Check tools "Penpot screens = engine pixels" {
        param($log)
        $previews = @(Get-ChildItem (Join-Path $sandbox "art/ui/preview") -Filter *.png -ErrorAction SilentlyContinue)
        if ($previews.Count -eq 0) { return "SKIP: no art/ui/preview images" }
        foreach ($p in $previews) {
            $png = Join-Path $out ("engine-" + $p.Name)
            $code = Run "$log.render" $editor "--project `"$sandbox`" --lang en --ui-render ui/$($p.BaseName).ui `"$png`""
            Get-Content "$log.render" | Add-Content $log
            if ($code -ne 0) { return $false }
            $diff = & $imageCompare $p.FullName $png --threshold 48 --max-bad-percent 1 --max-diff 255 2>&1
            "$($p.Name): $diff" | Add-Content $log
            if ($LASTEXITCODE -ne 0) { return $false }
        }
        return $true
    }
    Invoke-Check editor "Editor capture (edit mode)" {
        param($log)
        $png = Join-Path $out "editor.png"
        $code = Run $log $editor "--project `"$sandbox`" --frames 60 --capture `"$png`""
        return $code -eq 0 -and (Test-Path $png) -and -not (Has $log "\[ERROR\]")
    }
    # Scene editing is MkRender's (ROADMAP "Scene editing moves to MkRender" phase 6): the sandbox arena with an object selected, kinds from the game
    Invoke-Check editor "MkRender capture (scene editing)" {
        param($log)
        $mk = Join-Path $mkRenderRoot "$mkRenderBin/MkRender$exeExt"
        if (-not (Test-Path $mk)) { return "SKIP: MkRender not built ($mk)" }
        $png = Join-Path $out "mkrender.png"
        $code = Run $log $mk "--project `"$sandbox`" --frames 60 --select 25 --capture `"$png`""
        return $code -eq 0 -and (Test-Path $png) -and (Has $log "Opened")
    }
    # [UI] tab (DECISIONS 2026-11-11 "MkUI Designer is its own app"): the screen list draws; screens are edited in MkUI
    Invoke-Check editor "Editor UI tab" {
        param($log)
        $png = Join-Path $out "editor-ui.png"
        $code = Run $log $editor "--project `"$sandbox`" --frames 30 --ui --capture `"$png`""
        return $code -eq 0 -and (Test-Path $png) -and -not (Has $log "\[ERROR\]")
    }
    # Lookdev window (ROADMAP "Textures and materials part 3"): drawn to an offscreen target and shown in the window. No debug layer messages
    # (DX12 on Windows, the Vulkan validation layer on Linux when installed)
    Invoke-Check render "Editor look dev (offscreen, debug layer)" {
        param($log)
        $png = Join-Path $out "editor-lookdev.png"
        $code = Run $log $editor "--project `"$sandbox`" `"$sandbox/assets/scenes/styles.scene`" --frames 60 --lookdev --lookdev-model models/props/style_figure.glb --debug --capture `"$png`""
        return $code -eq 0 -and (Test-Path $png) -and -not (Has $log "\[ERROR\]") -and -not (Has $log "\[D3D12\]") -and -not (Has $log "\[Vulkan\]")
    }
    # Graphics regression test (ROADMAP "Graphics regression tests"): draws fixed scenes (engine\tests\golden\shots.txt) without UI and compares with reference images.
    # On differences, build\check\golden\<name>-diff.png (red = differing pixels). Different GPUs/drivers may differ slightly, so there's a threshold
    # The shots are drawn by the MkRender scene editor (repo MkRender in the workspace: build\<os>\bin, build\windows-vulkan\bin; SKIP when not built),
    # which draws scenes like the engine without the editor (ROADMAP "Scene editing moves to MkRender" phase 6)
    $goldenDir = Join-Path $root "engine/tests/golden"
    function Compare-Golden([string]$log, [string]$exe, [string]$suffix) {
        if (-not (Test-Path $exe)) { return "SKIP: MkRender not built ($exe)" }
        $dir = Join-Path $out "golden$suffix"
        $code = Run $log $exe "--project `"$sandbox`" --render-golden `"$goldenDir/shots.txt`" `"$dir`""
        if ($code -ne 0) { return "render failed" }
        $problems = @()
        foreach ($png in Get-ChildItem $dir -Filter *.png | Where-Object { $_.Name -notlike "*-diff.png" }) {
            $golden = Join-Path $goldenDir $png.Name
            if ($UpdateGolden -and $suffix -eq "") { Copy-Item $png.FullName $golden -Force; continue }
            if (-not (Test-Path $golden)) { $problems += "$($png.BaseName): no golden image (run check.ps1 -UpdateGolden)"; continue }
            $diff = Join-Path $dir ($png.BaseName + "-diff.png")
            $r = & $imageCompare $golden $png.FullName --threshold 8 --max-bad-percent 0.5 --max-diff 255 --diff-out $diff 2>&1
            Add-Content $log "$($png.Name): $($r | Select-Object -First 1)"
            if ($LASTEXITCODE -ne 0) { $problems += "$($png.BaseName): $($r | Select-Object -First 1)" }
        }
        if ($UpdateGolden -and $suffix -eq "") { return "SKIP: golden images updated in engine/tests/golden" }
        if ($problems.Count -gt 0) { return ($problems -join "; ") }
        return $true
    }
    Invoke-Check render "Graphics regression (golden images)" { param($log) Compare-Golden $log (Join-Path $mkRenderRoot "$mkRenderBin/MkRender$exeExt") "" }
    Invoke-Check editor "Editor play (solo, shadow)" {
        param($log)
        $png = Join-Path $out "editor-play.png"
        $code = Run $log $editor "--project `"$sandbox`" --frames 180 --play --bot --capture `"$png`""
        return $code -eq 0 -and (Test-Path $png) -and (Has $log "Play mode") -and -not (Has $log "Shadow simulation diverged")
    }
    Invoke-Check editor "Editor play coop (2 players)" {
        param($log)
        $png = Join-Path $out "editor-play-coop.png"
        $code = Run $log $editor "--project `"$coop`" --frames 300 --play --players 2 --bot --capture `"$png`""
        return $code -eq 0 -and (Test-Path $png) -and (Has $log "Play mode") -and -not (Has $log "Shadow simulation diverged")
    }
    # RHI backends (ROADMAP stage 2 "RHI layer"): does the Vulkan editor draw the same scene the same as DX12, with no validation layer errors.
    # The editor edit screen is the same every run (the game screen changes over time). The status bar (fps) is excluded.
    # Linux has no DX12: the Editor build is already Vulkan, so the validation items run on it and the DX12 comparisons SKIP
    $noDx12 = "SKIP: no DX12 on Linux (the Editor build is Vulkan)"
    $vkEditorBin = if ($onWindows) { Join-Path (Get-NewBuildDir $root "VulkanEditor") "bin" } else { $editorBin }
    $vkEditor = Join-Path $vkEditorBin "MkEditor$exeExt"
    $noValidation = if ($onWindows) { "SKIP: Vulkan SDK not installed (validation layer)" } else { "SKIP: Vulkan validation layer not installed (apt install vulkan-validationlayers)" }
    Invoke-Check render "Vulkan editor build" { param($log) if (-not $onWindows) { return $noDx12 }; Build $log "VulkanEditor" }
    Invoke-Check render "Vulkan = DX12 (editor capture)" {
        param($log)
        if (-not $onWindows) { return $noDx12 }
        # The window layout must match: uses the DX12 editor's layout file
        $ini = Join-Path $editorBin "mealkit_editor.ini"
        if (Test-Path $ini) { Copy-Item $ini $vkEditorBin -Force }
        $dx = Join-Path $out "backend-dx12.png"
        $vk = Join-Path $out "backend-vulkan.png"
        $common = "--project `"$sandbox`" --frames 60 --capture"
        if ((Run "$log.dx12" $editor "$common `"$dx`"") -ne 0 -or -not (Test-Path $dx)) { return "DX12 capture failed" }
        if ((Run "$log.vulkan" $vkEditor "$common `"$vk`"") -ne 0 -or -not (Test-Path $vk)) { return "Vulkan capture failed" }
        # The log lines (DLL path/port/token/time differ per run) and status bar are excluded. In the default 1600x900 layout the bottom strip starts at about y = 498
        $output = & $imageCompare $dx $vk --ignore-bottom 490 --diff-out (Join-Path $out "backend-diff.png") 2>&1
        $output | Out-File -Encoding utf8 $log
        if ($LASTEXITCODE -ne 0) { return ($output | Select-Object -First 1) }
        return $true
    }
    Invoke-Check render "Graphics regression (Vulkan)" {
        param($log)
        if (-not $onWindows) { return "SKIP: MkRender on Linux is Vulkan, compared in 'Graphics regression (golden images)'" }
        Compare-Golden $log (Join-Path $mkRenderRoot "build/windows-vulkan/bin/MkRender$exeExt") "-vulkan"
    }
    Invoke-Check render "Vulkan validation layer (play)" {
        param($log)
        $png = Join-Path $out "vulkan-play.png"
        $code = Run $log $vkEditor "--project `"$sandbox`" --frames 180 --play --bot --debug --capture `"$png`""
        if (Has $log "validation layer unavailable") { return $noValidation }
        if ($code -ne 0 -or -not (Has $log "Play mode")) { return "play failed" }
        $issues = @(Select-String -Path $log -Pattern "\[Vulkan\]")
        if ($issues.Count -gt 0) { return "$($issues.Count) validation message(s)" }
        return $true
    }
    Invoke-Check render "Vulkan validation layer (look dev)" {
        param($log)
        if (-not $onWindows) { return "SKIP: on Linux this is 'Editor look dev (offscreen, debug layer)'" }
        $png = Join-Path $out "vulkan-lookdev.png"
        $code = Run $log $vkEditor "--project `"$sandbox`" `"$sandbox/assets/scenes/styles.scene`" --frames 60 --lookdev --lookdev-model models/props/style_figure.glb --debug --capture `"$png`""
        if (Has $log "validation layer unavailable") { return $noValidation }
        if ($code -ne 0 -or -not (Test-Path $png)) { return "capture failed" }
        $issues = @(Select-String -Path $log -Pattern "\[Vulkan\]")
        if ($issues.Count -gt 0) { return "$($issues.Count) validation message(s)" }
        return $true
    }
    Invoke-Check editor "Editor play (3 players)" {
        param($log)
        $png = Join-Path $out "editor-3p.png"
        $code = Run $log $editor "--project `"$sandbox`" --frames 400 --play --players 3 --bot --capture `"$png`""
        return $code -eq 0 -and (Has $log "Play mode: 3 player") -and -not (Has $log "Play stopped")
    }
    # Build failure: putting forbidden code in sim/ makes SimCheck stop the build, and the editor must still be able to play with the previous DLL
    $bad = Join-Path $root "samples/sandbox/sim/ZzCheckFailure.cpp"
    try {
        Set-Content -Path $bad -Value "// Temporary file created by tools/check.ps1 (SimCheck failure test)`r`n#include <random>`r`n" -Encoding UTF8
        Invoke-Check editor "SimCheck stops a bad build" {
            param($log)
            $ok = -not (Build $log "Editor")
            return $ok -and (Has $log "SIM002")
        }
        Invoke-Check editor "Editor keeps the old DLL on failure" {
            param($log)
            Run $log $editor "--project `"$sandbox`" --build-game --frames 30" | Out-Null
            return (Has $log "Build failed") -and (Has $log "Game module '.*' loaded")
        }
    } finally {
        Remove-Item $bad -Force -ErrorAction SilentlyContinue
    }
    Invoke-Check editor "Game code rebuild + load" {
        param($log)
        Run $log $editor "--project `"$sandbox`" --build-game --frames 30" | Out-Null
        return (Has $log "Game code build finished") -and (Has $log "Game module '.*' loaded") -and -not (Has $log "Build failed")
    }
    Invoke-Check project "New project + upgrade" {
        param($log)
        $projects = Join-Path ([IO.Path]::GetTempPath()) "mealkit-check-projects" # must be outside the engine folder
        Remove-Item -Recurse -Force $projects -ErrorAction SilentlyContinue
        $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/new_project.ps1" -Name CheckGame -Path $projects 2>&1
        $output += & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/upgrade_project.ps1" -Project "$projects/CheckGame" 2>&1
        $output | Out-File -Encoding utf8 $log
        $output += & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_layout.ps1" -Project "$projects/CheckGame" 2>&1
        $layoutOk = $LASTEXITCODE -eq 0 -and (($output -match "^OK layout: .* \(0 warning").Count -gt 0)
        # Game libraries: adding a header-only library works from view/ and is SimCheck SIM011 from sim/
        $lib = "$projects/CheckGame/third_party/checklib"
        New-Item -ItemType Directory -Force $lib | Out-Null
        Set-Content "$lib/checklib.h" "#pragma once`r`ninline int checkLib() { return 1; }" -Encoding UTF8
        Set-Content "$lib/LICENSE" "MIT" -Encoding UTF8
        Set-Content "$lib/mealkit.txt" "name checklib`r`nversion 1`r`nlicense MIT`r`nsource local`r`n" -Encoding UTF8
        Set-Content "$projects/CheckGame/source/sim/ZzLib.cpp" "#include `"checklib.h`"`r`n" -Encoding UTF8
        $sim = & "$releaseDir/tools/mealkit_simcheck$exeExt" "$projects/stamp" --third-party $lib "$projects/CheckGame/source/sim/ZzLib.cpp" 2>&1
        $output += $sim
        $simOk = ($sim -match "SIM011").Count -gt 0
        # Platform branches in sim/ are SIM015 (crossplay: every platform runs the same simulation code)
        Set-Content "$projects/CheckGame/source/sim/ZzPlatform.cpp" "#if defined(_WIN32) || __aarch64__`r`nint x;`r`n#endif`r`n" -Encoding UTF8
        $psim = & "$releaseDir/tools/mealkit_simcheck$exeExt" "$projects/stamp" "$projects/CheckGame/source/sim/ZzPlatform.cpp" 2>&1
        $output += $psim
        $simOk = $simOk -and ($psim -match "SIM015").Count -ge 2
        # Sound callbacks and names are view side: the runtime's headers and the generated one are SIM009
        Set-Content "$projects/CheckGame/source/sim/ZzSound.cpp" "#include <mkaudio/Mixer.h>`r`n#include `"mealkit_sounds.h`"`r`n" -Encoding UTF8
        $ssim = & "$releaseDir/tools/mealkit_simcheck$exeExt" "$projects/stamp" "$projects/CheckGame/source/sim/ZzSound.cpp" 2>&1
        $output += $ssim
        $simOk = $simOk -and ($ssim -match "SIM009").Count -ge 2
        # Source modules: a module's sim/ including game source/ is SIM013, a module not in requires is SIM014 (docs/MODULES.md)
        $mod = "$projects/CheckGame/modules/checkmod"
        New-Item -ItemType Directory -Force "$mod/sim" | Out-Null
        Set-Content "$mod/module.txt" "@format module 1`r`nname checkmod`r`nversion 0.1.0`r`nrequires`r`n" -Encoding UTF8
        Set-Content "$mod/sim/Bad.cpp" "#include `"source/World.h`"`r`n#include `"othermod/sim/X.h`"`r`n" -Encoding UTF8
        New-Item -ItemType Directory -Force "$projects/CheckGame/modules/othermod/sim" | Out-Null
        Set-Content "$projects/CheckGame/modules/othermod/module.txt" "@format module 1`r`nname othermod`r`nversion 0.1.0`r`n" -Encoding UTF8
        $msim = & "$releaseDir/tools/mealkit_simcheck$exeExt" "$projects/stamp" --modules "$projects/CheckGame/modules" "$mod/sim/Bad.cpp" 2>&1
        $output += $msim
        $simOk = $simOk -and ($msim -match "SIM013").Count -gt 0 -and ($msim -match "SIM014").Count -gt 0
        $output | Out-File -Encoding utf8 $log
        $ok = (Test-Path "$projects/CheckGame/.mealkit-template") -and (($output -match "^Done: 0 change").Count -gt 0) -and $layoutOk -and $simOk
        Remove-Item -Recurse -Force $projects -ErrorAction SilentlyContinue
        return $ok
    }
    Invoke-Check project "Empty template builds and plays" {
        param($log)
        # tools\new_project.ps1 -Template empty: its own sim/view/app (no menus or match flow since 2026-11-15). Builds the game DLL against
        # the engine's Editor build, plays 2 bot players in the editor (shadow simulation on), then checks upgrade and layout
        if (-not (Test-Path "$editorDir/MealKitTargets.cmake")) { return "SKIP: no Editor build (build.bat Editor)" }
        $projects = Join-Path ([IO.Path]::GetTempPath()) "mealkit-check-empty" # must be outside the engine folder
        Remove-Item -Recurse -Force $projects -ErrorAction SilentlyContinue
        $output = & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/new_project.ps1" -Name EmptyCheck -Path $projects -Template empty 2>&1
        $output += & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/upgrade_project.ps1" -Project "$projects/EmptyCheck" -Source 2>&1
        $output += & $ps -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/check_layout.ps1" -Project "$projects/EmptyCheck" 2>&1
        $output | Out-File -Encoding utf8 $log
        $created = ($output -match "empty template").Count -gt 0 -and ($output -match "^Done: 0 change").Count -gt 0 -and
                   ($output -match "^OK layout: .* \(0 warning").Count -gt 0
        $build = "$log.build.txt"
        $code = if ($onWindows) { Run $build "$projects/EmptyCheck/build.bat" "Editor" } else { Run $build $ps "-NoProfile -File `"$projects/EmptyCheck/build.ps1`" Editor" }
        $built = $code -eq 0 -and (Has $build "Build OK")
        $play = "$log.play.txt"
        if ($built) { Run $play $editor "--project `"$projects/EmptyCheck`" --play --players 2 --bot --frames 300" | Out-Null }
        $played = $built -and (Has $play "Game module 'EmptyCheck' loaded") -and (Has $play "Match 1 started with 2") -and -not (Has $play "ERROR|desync")
        Get-Content $build, $play -ErrorAction SilentlyContinue | Add-Content $log
        if ($created -and $played) { Remove-Item -Recurse -Force $projects -ErrorAction SilentlyContinue }
        return $created -and $played
    }
    Invoke-Check project "Module tool (add / update / remove)" {
        param($log)
        # tools\module.ps1 (docs/MODULES.md): add from a folder → the game edits one file → update to a new version (edited files become .new, vanished files are deleted)
        # → removal refused while source/ includes it → re-add from a git tag
        $ErrorActionPreference = "Continue" # refusals and git notices go to stderr. Results are checked via exit codes and files
        $t = Join-Path ([IO.Path]::GetTempPath()) "mealkit-check-modules"
        Remove-Item -Recurse -Force $t -ErrorAction SilentlyContinue
        $proj = "$t/Game"; $src = "$t/mod-cool"
        New-Item -ItemType Directory -Force "$proj/source/sim", "$src/sim", "$src/tests" | Out-Null
        [IO.File]::WriteAllText("$proj/mealkit.project", "@format project 1`nname Game`n")
        [IO.File]::WriteAllText("$src/module.txt", "@format module 1`nname cool`nversion 0.1.0`n")
        foreach ($f in "A", "B", "Gone") { [IO.File]::WriteAllText("$src/sim/$f.h", "$f 1") }
        [IO.File]::WriteAllText("$src/tests/T.cpp", "t")
        $tool = "$PSScriptRoot/module.ps1"
        $modOut = [Collections.Generic.List[string]]::new() # $out is check.ps1's log folder
        function Mod { & $ps -NoProfile -ExecutionPolicy Bypass -File $tool @args -Project $proj 2>&1 | ForEach-Object { $modOut.Add("$_") }; return $LASTEXITCODE }
        $ok = (Mod add $src) -eq 0 -and -not (Test-Path "$proj/modules/cool/tests") -and (Test-Path "$proj/modules/cool/module.files")
        [IO.File]::WriteAllText("$proj/modules/cool/sim/B.h", "B mine")
        [IO.File]::WriteAllText("$src/module.txt", "@format module 1`nname cool`nversion 0.2.0`n")
        foreach ($f in "A", "B") { [IO.File]::WriteAllText("$src/sim/$f.h", "$f 2") }
        Remove-Item "$src/sim/Gone.h"
        $ok = $ok -and (Mod update cool) -eq 0
        $ok = $ok -and (Get-Content "$proj/modules/cool/sim/A.h") -eq "A 2" -and (Get-Content "$proj/modules/cool/sim/B.h") -eq "B mine" -and
            (Test-Path "$proj/modules/cool/sim/B.h.new") -and -not (Test-Path "$proj/modules/cool/sim/Gone.h")
        [IO.File]::WriteAllText("$proj/source/sim/W.h", "#include `"cool/sim/A.h`"`n")
        $ok = $ok -and (Mod remove cool) -ne 0 -and (Test-Path "$proj/modules/cool")
        $ok = $ok -and (Mod remove cool -Force) -eq 0 -and -not (Test-Path "$proj/modules/cool")
        Push-Location $src
        git init -q; git -c user.name=check -c user.email=check@localhost add -A 2>$null; git -c user.name=check -c user.email=check@localhost commit -qm v 2>$null; git tag v0.2.0
        Pop-Location
        $ok = $ok -and (Mod add "file:///$($src.Replace('\', '/'))#v0.2.0") -eq 0 -and
            ((Get-Content "$proj/modules/cool/module.files") -match "^source git .* v0\.2\.0 [0-9a-f]{40}$").Count -eq 1
        # Registry names: find/add via a local index.json (shaped like MealKit-Modules tools/build_index.py), refused if the commit differs
        $commit = (git -C $src rev-parse HEAD).Trim()
        $repo = "file:///$($src.Replace('\', '/'))"
        $index = "$t/index.json"
        $writeIndex = { param($c) [IO.File]::WriteAllText($index, (@{ format = 1; modules = @(@{ name = "cool"; repo = $repo; author = "check"; title = "Cool";
            summary = "check module"; tags = @("timer"); latest = "0.2.0"; versions = @(@{ version = "0.2.0"; tag = "v0.2.0"; commit = $c;
            engine = ((Get-Content "$root/VERSION") -replace '^(\d+\.\d+).*$', '$1'); requires = @() }) }) } | ConvertTo-Json -Depth 6)) }
        & $writeIndex $commit
        $ok = $ok -and (Mod remove cool -Force) -eq 0 -and (Mod search timer -Index $index) -eq 0 -and ($modOut -match "^cool 0\.2\.0").Count -ge 1
        $ok = $ok -and (Mod add cool -Index $index) -eq 0 -and
            ((Get-Content "$proj/modules/cool/module.files") -match "^source registry cool 0\.2\.0 $commit ").Count -eq 1
        # A version for a later engine patch isn't offered, one for this patch is, and -All never goes back to an older version
        $version = (Get-Content "$root/VERSION").Trim() -replace '^(\d+\.\d+\.\d+).*$', '$1'
        $later = $version -replace '\d+$', "$([int]($version -split '\.')[-1] + 1)"
        $one = { param($v, $e) @{ version = $v; tag = "v$v"; commit = $commit; engine = $e; requires = @() } }
        $writeVersions = { param($list) [IO.File]::WriteAllText($index, (@{ format = 1; modules = @(@{ name = "cool"; repo = $repo; author = "check"; title = "Cool";
            summary = "check module"; tags = @("timer"); latest = $list[0].version; versions = $list }) } | ConvertTo-Json -Depth 6)) }
        & $writeVersions @((& $one "0.3.0" $later), (& $one "0.2.0" $version))
        $modOut.Clear()
        $ok = $ok -and (Mod search timer -Index $index) -eq 0 -and ($modOut -match "^cool 0\.2\.0").Count -eq 1
        & $writeVersions @((& $one "0.2.0" $later), (& $one "0.1.0" $version))
        $modOut.Clear()
        $ok = $ok -and (Mod update -All -Index $index) -eq 0 -and ($modOut -match "^Every module is at the newest").Count -eq 1
        & $writeIndex ("0" * 40)
        $ok = $ok -and (Mod remove cool -Force) -eq 0 -and (Mod add cool -Index $index) -ne 0 -and -not (Test-Path "$proj/modules/cool")
        $modOut | Out-File -Encoding utf8 $log
        Remove-Item -Recurse -Force $t -ErrorAction SilentlyContinue
        return $ok
    }
    Invoke-Check export "Export build" {
        param($log)
        if (-not (Build $log "Export")) { return $false }
        foreach ($name in "sandbox", "coop", "racing") { # every reference sample ships
            $exe = Join-Path $root "samples/$name/export/$MealKitBuildOs/$name/$name$exeExt"
            if (-not (Test-Path $exe)) { return "$exe missing" }
            # Shipping builds have no live connection server (MEALKIT_LIVE=0) and no dev project folder
            $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($exe))
            # Linux/macOS: the linker keeps a merged string section whole, so the text stays even with the server code gone: the run log decides there
            if ($onWindows -and $text.Contains("Live server (")) { return "$exe contains the live server (MEALKIT_LIVE should be 0)" }
            if ($text.Contains($root.Replace("\", "/"))) { return "$exe contains the dev project folder" }
            # The shipped pack plays: the cooked game runs a bot match from export\ (no source assets)
            $code = Run "$log.$name" $exe "--bot --mute --vsync 0 --exit-tick 120"
            if ($code -ne 0 -or -not (Has "$log.$name" "^FINAL")) { return "$name export did not run (see $log.$name)" }
            if (Has "$log.$name" "Live server \(") { return "$name export opened the live server (MEALKIT_LIVE should be 0)" }
        }
        return $true
    }
}

$failed = @($results | Where-Object { -not $_.Ok })
# If all determinism groups passed, record the key (the next check skips if the key is the same)
$detResults = @($results | Where-Object { $_.Group -eq "det" })
if ($detKey -and $detResults.Count -gt 0 -and @($detResults | Where-Object { -not $_.Ok }).Count -eq 0) {
    New-Item -ItemType Directory -Force $stateDir | Out-Null
    Set-Content -Path $detKeyFile -Value $detKey -Encoding ASCII
}
$skipped = @($results | Where-Object { $_.Skipped })
$warned = @($results | Where-Object { $_.Warned })
$total = ($results | Measure-Object -Property Seconds -Sum).Sum
Write-Host ("{0} passed, {1} warned, {2} skipped, {3} failed, {4:N0}s total" -f ($results.Count - $failed.Count - $skipped.Count - $warned.Count), $warned.Count, $skipped.Count, $failed.Count, $total) `
    -ForegroundColor $(if ($failed.Count -eq 0) { "Green" } else { "Red" })
if ($failed.Count -gt 0) { exit 1 }
exit 0
