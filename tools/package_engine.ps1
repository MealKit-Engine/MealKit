# Packs this engine as one zip that MkManager installs without building (ROADMAP R2, docs/DECISIONS.md 2026-11-12):
#   tools\package_engine.ps1 [-Out <folder>] [-Config Editor]      (Windows PowerShell 5.1 or PowerShell 7 on Windows and Linux)
# Contents: every tracked file except docs/ and .github/ (sources stay: a game whose engine modules or compiler differ compiles the engine),
# plus the ready Editor build: build\<os>\Editor\bin (MkEditor.exe, mealkit.dll, mealkit_navbake.exe), engine\mealkit.lib, tools\*.exe and
# (Linux: bin\MkEditor, bin\libmealkit.so [moved from engine\ so the editor's $ORIGIN runpath finds it], tools\mealkit_simcheck, ...) and
# MealKitTargets.cmake with its absolute paths turned relative, so the extracted folder works wherever it lands.
# Also the engine's built libraries for a game's Release, Export and Headless builds (build\<os>\Libs<Config>, made by build.ps1 with those
# names; cmake/MealKitLibs.cmake uses them when they fit a project). Without them the package works too, and games compile the engine.
# An INSTALLED file marks the package: tools\build.ps1 then links a game's editor build against it without rebuilding the engine.
# Writes <Out>\mealkit-engine-<VERSION>-windows-x64.zip (linux-x64 on Linux) and prints its name, size and SHA-256 (for the release index.json).
param(
    [string]$Out = "",
    [string]$Config = "Editor"
)
$ErrorActionPreference = "Stop"
$onLinux = ($PSVersionTable.PSVersion.Major -ge 6) -and $IsLinux
$platform = if ($onLinux) { "linux-x64" } else { "windows-x64" }
if ($onLinux -and (& uname -m) -ne "x86_64") { Write-Host "[MealKit] only x86_64 Linux is packaged"; exit 1 }
$exeExt = if ($onLinux) { "" } else { ".exe" }
$engine = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path.TrimEnd("\", "/")
if (-not $Out) { $Out = Join-Path $engine "build/package" }
$version = (Get-Content (Join-Path $engine "VERSION") -Raw).Trim()
. (Join-Path $PSScriptRoot "build_dirs.ps1")
# The package has the build/<os>/<Config> layout (tools/build_dirs.ps1), so it's made from that tree only
$sdkRel = "build/$MealKitBuildOs/$Config"
$sdk = Get-NewBuildDir $engine $Config
$targets = Join-Path $sdk "MealKitTargets.cmake"
# The engine library: mealkit.dll (bin) + mealkit.lib (engine) on Windows, libmealkit.so (engine) on Linux
$libFiles = if ($onLinux) { @("engine/libmealkit.so") } else { @("bin/mealkit.dll", "engine/mealkit.lib") }
foreach ($f in @($targets, (Join-Path $sdk "bin/MkEditor$exeExt")) + @($libFiles | ForEach-Object { Join-Path $sdk $_ })) {
    if (-not (Test-Path $f)) { Write-Host "[MealKit] $f not found. Build $Config first."; exit 1 }
}

$stage = Join-Path $Out "mealkit-engine-$version"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $stage | Out-Null

# 1) Tracked files (the working tree's copies), without the docs
Push-Location $engine
$files = & git ls-files -z
Pop-Location
if ($LASTEXITCODE -ne 0) { Write-Host "[MealKit] git ls-files failed"; exit 1 }
$count = 0
foreach ($rel in ($files -split "`0")) {
    if (-not $rel -or $rel -match '^(docs|\.github)/') { continue }
    $src = Join-Path $engine $rel
    if (-not (Test-Path -LiteralPath $src -PathType Leaf)) { continue } # deleted in the working tree
    $dst = Join-Path $stage $rel
    $dir = Split-Path $dst -Parent
    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
    Copy-Item -LiteralPath $src -Destination $dst
    $count++
}

# 2) The Editor build a game DLL links against (no .pdb/.ilk, no test leftovers, no sample game DLLs: the Manager builds those on open)
$binOut = Join-Path $stage "$sdkRel/bin"
New-Item -ItemType Directory -Force $binOut, (Join-Path $stage "$sdkRel/engine"), (Join-Path $stage "$sdkRel/tools") | Out-Null
if ($onLinux) {
    Copy-Item (Join-Path $sdk "bin/MkEditor") $binOut
    Copy-Item (Join-Path $sdk "bin/mealkit_navbake") $binOut # MkRender bakes navigation meshes with it
    Copy-Item (Join-Path $sdk "engine/libmealkit.so") $binOut # beside the editor: its runpath is $ORIGIN (the build tree's engine/ folder isn't shipped)
    Get-ChildItem (Join-Path $sdk "bin") -Filter *.so* -File | Where-Object { $_.Name -notlike "libmealkit.so*" -and $_.Name -notlike "*_game.so" } |
        ForEach-Object { Copy-Item $_.FullName $binOut } # runtime libraries beside the editor, if any
    Get-ChildItem (Join-Path $sdk "tools") -File | Where-Object { $_.Extension -eq "" } | ForEach-Object { Copy-Item $_.FullName (Join-Path $stage "$sdkRel/tools") }
} else {
    # mealkit_navbake: MkRender bakes navigation meshes with it
    foreach ($name in @("MkEditor.exe", "mealkit.dll", "mealkit_navbake.exe")) { Copy-Item (Join-Path $sdk "bin\$name") $binOut }
    Get-ChildItem (Join-Path $sdk "bin") -Filter *.dll | Where-Object { $_.Name -ne "mealkit.dll" -and $_.Name -notlike "*_game.dll" } |
        ForEach-Object { Copy-Item $_.FullName $binOut } # runtime DLLs beside the editor (SDL, dxcompiler, ...), if any
    Copy-Item (Join-Path $sdk "engine\mealkit.lib") (Join-Path $stage "$sdkRel/engine")
    Get-ChildItem (Join-Path $sdk "tools") -Filter *.exe | ForEach-Object { Copy-Item $_.FullName (Join-Path $stage "$sdkRel/tools") }
}

# 3) MealKitTargets.cmake: <engine> → path relative to the file (it sits in <engine>\build\<os>\<Config>)
$text = [IO.File]::ReadAllText($targets)
$root = $engine.Replace("\", "/")
$text = $text.Replace($root + "/", '${CMAKE_CURRENT_LIST_DIR}/../../../')
if ($onLinux) { $text = $text.Replace('${CMAKE_CURRENT_LIST_DIR}/../../../' + $sdkRel + '/engine/libmealkit.so', '${CMAKE_CURRENT_LIST_DIR}/bin/libmealkit.so') }
if ($text.Contains($root)) { Write-Host "[MealKit] MealKitTargets.cmake still has $root after rewriting"; exit 1 }
[IO.File]::WriteAllText((Join-Path $stage "$sdkRel/MealKitTargets.cmake"), $text)

# 4) The built libraries: every file MealKitTargets.cmake names (static libraries and build tools; object files are inside the libraries already)
$libs = @()
foreach ($name in @("LibsRelease", "LibsExport") + @(if ($onLinux) { "LibsHeadless" })) {
    $tree = Get-NewBuildDir $engine $name
    $list = Join-Path $tree "MealKitTargets.cmake"
    $info = Join-Path $tree "MealKitLibs.txt"
    if (-not (Test-Path $list) -or -not (Test-Path $info)) {
        Write-Host "[MealKit] No $name build: games made with this package compile the engine for it. Build $name first to put it in."
        continue
    }
    if (-not (Select-String -Path $info -Pattern "^engine $([regex]::Escape($version))$" -Quiet)) { Write-Host "[MealKit] $name is of another engine version. Build it again."; exit 1 }
    $treeRel = "build/$MealKitBuildOs/$name"
    $text = [IO.File]::ReadAllText($list)
    $prefix = "$root/$treeRel/"
    $named = [regex]::Matches($text, [regex]::Escape($prefix) + '[^";]+') | ForEach-Object { $_.Value.Substring($prefix.Length) } | Sort-Object -Unique
    foreach ($rel in $named) {
        if ($rel -match '(^|/)CMakeFiles/') { continue }
        $src = Join-Path $tree $rel
        if (Test-Path -LiteralPath $src -PathType Container) { Write-Host "[MealKit] $name needs the folder $rel of its build tree, which isn't packaged"; exit 1 }
        if (-not (Test-Path -LiteralPath $src -PathType Leaf)) { Write-Host "[MealKit] $src not found. Build $name again."; exit 1 }
        $dst = Join-Path $stage "$treeRel/$rel"
        New-Item -ItemType Directory -Force (Split-Path $dst -Parent) | Out-Null
        Copy-Item -LiteralPath $src -Destination $dst
    }
    $text = $text.Replace("$root/", '${CMAKE_CURRENT_LIST_DIR}/../../../')
    if ($text.Contains($root)) { Write-Host "[MealKit] MealKitTargets.cmake of $name still has $root after rewriting"; exit 1 }
    [IO.File]::WriteAllText((Join-Path $stage "$treeRel/MealKitTargets.cmake"), $text)
    Copy-Item $info (Join-Path $stage $treeRel)
    $libs += $name
}

# 5) Marker
$commit = (& git -C $engine rev-parse HEAD).Trim()
[IO.File]::WriteAllText((Join-Path $stage "INSTALLED"), "version $version`ncommit $commit`nconfig $Config`n")

$zip = Join-Path $Out "mealkit-engine-$version-$platform.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [IO.Compression.CompressionLevel]::Optimal, $false)
$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
$size = (Get-Item $zip).Length
Write-Host "[MealKit] Packed $count tracked files + Editor build$(if ($libs) { " + " + ($libs -join " + ") })"
Write-Host "[MealKit] $zip"
Write-Host "size $size"
Write-Host "sha256 $hash"
exit 0
