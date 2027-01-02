# Which checks a set of changed files needs: the table tools/check.ps1 -Changed and tools/prepush.ps1 share (dot-source it).

# Groups that run when an engine folder (engine/core/<module> or modules/<module>) is modified. core/platform (and folders not in the table) run everything except export.
# Unit tests run only the area with the same name (TEST_CASE(area, ...)). "det!" = the determinism group regardless of the determinism key
$folderGroups = @{
    jobs = "unit det game editor render"; net = "unit det game editor"; physics = "unit det game editor"; sim = "unit det game editor"; data = "unit det game editor"
    scene = "unit det game editor render"; asset = "unit det game render"; game = "unit det! game editor project"
    live = "unit game tools"; loc = "unit game editor"; input = "unit game editor"; settings = "unit game"; ui = "unit game tools editor"
    rhi = "unit game render"; render = "unit game render"; online = "game"; debug = "game editor"; audio = "game"; feedback = "game editor"
    editor = "editor tools render"; camera = "unit game editor"; voice = "unit game"; script = "unit game"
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
    @('^tools/(upgrade_project|upgrade_test|convert_formats)\.ps1$', 'project upgrade'),
    @('^(VERSION$|tools/(new|upgrade|rename)_project|tools/project_common|tools/module\.ps1$)', 'project'),
    @('^tools/blender-addon/', 'tools'),
    @('^tools/(mp_test|record_replay|ci_|desync_diff)', 'det!'), @('^tools/(live_probe|compare_images)', 'game render tools'),
    @('^tools/(check_|translate\.ps1$|gen_notices|assert_samples|sample\.ps1|lock_repo)', 'static'), @('^tools/(check\.ps1$|changed_areas|affected_tests|build_cache|prepush|changelog\.ps1$|windows-wine\.sh$)', ''), @('^tools/update_mkaudio', 'folder:audio'), @('^tools/update_mkrender', 'folder:render'),
    @('^(cmake/|CMakeLists\.txt$|engine/CMakeLists\.txt$|build\.bat$|editor\.bat$|tools/build_project)', 'full')
)

# files: paths relative to the engine repository. Returns
#   Groups     names of check groups (tools/check.ps1 $allGroups, export aside)
#   UnitAreas  areas for mealkit_tests --only, $null = all of them (empty: no unit test belongs to the change)
#   DetForced  the determinism group runs whatever the simulation key says
function Get-ChangedChecks([string]$root, [string[]]$files) {
    $everything = "static", "unit", "det", "game", "tools", "render", "editor", "project"
    $groups = @{}
    $areas = @{}
    $allUnit = $false
    $detForced = $false
    foreach ($f in $files) {
        $tokens = $null
        foreach ($rule in $pathRules) {
            $m = [regex]::Match($f, $rule[0])
            if ($m.Success) { $tokens = $m.Result($rule[1]); break }
        }
        if ($null -eq $tokens) { Write-Host "  $f -> full (no rule in changed_areas.ps1)" -ForegroundColor Yellow; $tokens = "full" }
        foreach ($t in $tokens.Split(" ", [StringSplitOptions]::RemoveEmptyEntries)) {
            if ($t.StartsWith("folder:")) {
                $folder = $t.Substring(7)
                if ($folderGroups.ContainsKey($folder)) { $areas[$folder] = $true; $tokenGroups = $folderGroups[$folder].Split(" ") }
                else { $tokenGroups = @("full") } # core, platform
            } else { $tokenGroups = @($t) }
            foreach ($g in $tokenGroups) {
                if ($g -eq "full") { $everything | ForEach-Object { $groups[$_] = $true }; $allUnit = $true; $detForced = $true }
                elseif ($g -eq "unit-all") { $groups["unit"] = $true; $allUnit = $true }
                elseif ($g -eq "det!") { $groups["det"] = $true; $detForced = $true }
                else { $groups[$g] = $true }
            }
        }
    }
    $unitAreas = $null
    if (-not $allUnit) {
        # Only areas that have unit tests (first argument of TEST_CASE; the modules bring their own)
        $testFiles = @(Get-ChildItem (Join-Path $root "engine/tests/*.cpp"), (Join-Path $root "modules/*/tests/*.cpp"), (Join-Path $root "editor/tests/*.cpp") -File -ErrorAction SilentlyContinue)
        $testAreas = @($testFiles | Select-String -Pattern '^TEST_CASE\((\w+),' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique)
        $unitAreas = @($areas.Keys | Where-Object { $testAreas -contains $_ } | Sort-Object)
        # A change to a test file runs what that file tests
        $changedTests = @($files | Where-Object { $_ -match '/tests/[^/]+\.cpp$' } | ForEach-Object { Join-Path $root $_ } | Where-Object { Test-Path $_ })
        if ($changedTests.Count) {
            $unitAreas = @(@($unitAreas) + @(Select-String -Path $changedTests -Pattern '^TEST_CASE\((\w+),' | ForEach-Object { $_.Matches[0].Groups[1].Value }) | Sort-Object -Unique)
        }
        if ($unitAreas.Count) { $groups["unit"] = $true }
    }
    if ($groups.Count -gt 0) { $groups["static"] = $true }
    return [pscustomobject]@{ Groups = @($groups.Keys); UnitAreas = $unitAreas; DetForced = $detForced }
}
