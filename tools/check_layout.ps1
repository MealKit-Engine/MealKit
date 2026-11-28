# Project folder layout check (docs/CODING_MODEL.md "Project folder layout", "Placing external libraries"). Shared by check.ps1, Export, and the editor (when opening a project).
#   powershell -ExecutionPolicy Bypass -File tools\check_layout.ps1 [-Project <folder>]    default is the engine repo (sample project)
# Output: "error: <path>: <message>" / "warning: <path>: <message>" lines, then "OK layout ..." or "FAIL layout ...". Exit code 1 on errors.
# - Directly under assets/: only kind folders and designated single files
# - Inside kind folders: only that kind's extensions (subfolders are free)
# - External tool sources (.blend, .psd ...) don't go in assets/ → art/
# - modules/<name>/: module.txt (name = folder name), module assets in modules/<name>/assets/<kind>/ (same rules as above, docs/MODULES.md)
# - third_party/<lib>/: LICENSE and mealkit.txt (name/version/license/source), permissive licenses, no libraries the engine already has
# - Warns if designated folders are missing (tools\upgrade_project.ps1 creates them)
param(
    [string]$Project = ""
)
$ErrorActionPreference = "Stop"
$engine = (Resolve-Path (Split-Path -Parent $PSScriptRoot)).Path
if ($Project -eq "") { $Project = Join-Path $engine "samples/sandbox" }
$Project = (Resolve-Path $Project).Path.TrimEnd("\")
# The engine repo's reference samples (samples\<name>): code is in sim/ view/ app/ next to assets/, libraries are the engine's
$isEngine = (Split-Path -Parent $Project) -ieq (Join-Path $engine "samples")
$utf8 = New-Object System.Text.UTF8Encoding $false
. (Join-Path $PSScriptRoot "project_common.ps1")
. (Join-Path $PSScriptRoot "vendor_header.ps1")

# Kind folder → extensions (CODING_MODEL "Project folder layout")
$kinds = [ordered]@{
    "scenes"   = @(".scene")
    "prefabs"  = @(".prefab")
    "models"   = @(".glb", ".gltf", ".bin")
    "textures" = @(".png", ".jpg", ".jpeg", ".hdr", ".dds", ".ktx2")
    "sounds"   = @(".wav", ".ogg")
    "effects"  = @(".efkefc", ".efk", ".fx", ".png")
    "ui"       = @(".ui", ".png")
    "fonts"    = @(".ttf", ".otf", ".txt")
    "tables"   = @(".table")
    "animation" = @(".anim")
    "cutscenes" = @(".cutscene")
    "dialogue" = @(".dialogue")
    "strings"  = @(".txt")
    "lut"      = @(".cube")
    "probes"   = @(".mkprobe")
    "terrain"  = @(".png", ".scatter")
}
$singleFiles = @("game.tuning", "view.tuning", "input.bindings", "game.feedback", "sounds.events")
$sourceFormats = @(".blend", ".blend1", ".psd", ".psb", ".kra", ".xcf", ".penpot", ".fig", ".spp", ".sbs", ".sbsar",
    ".max", ".ma", ".mb", ".fbx", ".obj", ".aup3", ".rpp", ".flp", ".als", ".efkproj", ".drp", ".zip", ".7z")
$alwaysOk = @(".gitkeep", ".autosave")
$licenses = @("MIT", "MIT-0", "BSD-2-Clause", "BSD-3-Clause", "Zlib", "Unlicense", "PublicDomain", "CC0-1.0", "OFL-1.1", "BSL-1.0", "ISC")
$sdkFolders = @("steamworks", "eos")
$topFolders = @("source", "assets", "art", "modules", "third_party")

$errors = @()
$warnings = @()
function Rel([string]$path) { return $path.Substring($Project.Length + 1).Replace("\", "/") }
function Err([string]$path, [string]$msg) { $script:errors += "error: $(Rel $path): $msg" }
function Warn([string]$path, [string]$msg) { $script:warnings += "warning: $(Rel $path): $msg" }

# ---------------------------------------------------------------- Designated folders
$wanted = if ($isEngine) { @("assets") } else { $topFolders }
foreach ($f in $wanted) {
    if (-not (Test-Path (Join-Path $Project $f))) { $warnings += "warning: $($f)/: missing folder (tools/upgrade_project.ps1 creates it)" }
}

# ---------------------------------------------------------------- assets/ (project, and modules/<name>/assets/ per module)
function Check-Assets([string]$assets, [bool]$wantKinds) {
    if (-not (Test-Path $assets)) { return }
    $label = (Rel $assets) + "/"
    $depth = $label.Split("/").Count - 1 # which path segment the kind folder is
    if ($wantKinds) {
        foreach ($k in $kinds.Keys) {
            if (-not (Test-Path (Join-Path $assets $k))) { $script:warnings += "warning: $label$($k)/: missing kind folder (tools/upgrade_project.ps1 creates it)" }
        }
    }
    foreach ($item in Get-ChildItem $assets -Force) {
        if ($item.PSIsContainer) {
            if (-not $kinds.Contains($item.Name.ToLowerInvariant())) {
                Err $item.FullName "unknown folder in $label (kind folders: $($kinds.Keys -join ', '))"
            }
        } elseif ($alwaysOk -notcontains $item.Extension.ToLowerInvariant() -and $singleFiles -notcontains $item.Name.ToLowerInvariant()) {
            Err $item.FullName "files directly in $label are only $($singleFiles -join ', '). Move it into a kind folder"
        }
    }
    foreach ($file in Get-ChildItem $assets -Recurse -File -Force) {
        $ext = $file.Extension.ToLowerInvariant()
        if ($alwaysOk -contains $ext -or $file.Name -ieq ".gitkeep") { continue }
        if ($ext -eq ".fbx") {
            Err $file.FullName "FBX is not read by the engine. Convert it: tools\fbx_to_glb.ps1 -Path <file>.fbx -Out <project>\assets\models (Blender, no window), and keep the .fbx in art/ ($label ships with the game)"
            continue
        }
        if ($sourceFormats -contains $ext) {
            Err $file.FullName "source files of external tools go in art/ ($label ships with the game)"
            continue
        }
        $relParts = (Rel $file.FullName).Split("/")
        if ($relParts.Count -lt $depth + 2) { continue } # files directly under assets were checked above
        $kind = $relParts[$depth].ToLowerInvariant()
        if ($kinds.Contains($kind) -and $kinds[$kind] -notcontains $ext) {
            Err $file.FullName "'$ext' does not belong in $label$kind/ (expected $($kinds[$kind] -join ' '))"
        }
    }
}
Check-Assets (Join-Path $Project "assets") $true

# ---------------------------------------------------------------- modules/ (docs/MODULES.md)
# Per folder: module.txt (name = folder name), only designated items at the module top level, assets in the module's assets/<kind>/ (same rules as above)
$moduleTop = @("module.txt", "module.files", "sim", "view", "app", "assets", "art", "docs", "tests", ".github", ".gitignore", ".gitattributes", "license", "license.md", "license.txt", "readme.md")
$modulesDir = Join-Path $Project "modules"
if (Test-Path $modulesDir) {
    foreach ($m in Get-ChildItem $modulesDir -Directory -Force) {
        $metaPath = Join-Path $m.FullName "module.txt"
        if ((Test-Path $metaPath) -and (Select-String -LiteralPath $metaPath -Pattern '^\s*type\s+engine\s*$' -Quiet)) { continue } # an engine module (its own layout, docs/ENGINE_MODULES.md)
        $metaFile = Join-Path $m.FullName "module.txt"
        if (-not (Test-Path $metaFile)) { Err $m.FullName "module.txt is missing (name, version, engine, requires)"; continue }
        $name = ""
        foreach ($line in [IO.File]::ReadAllLines($metaFile, $utf8)) {
            if ($line -match '^\s*name\s+(\S+)') { $name = $Matches[1] }
        }
        if ($name -cne $m.Name) { Err $metaFile "'name $name' must match the folder name '$($m.Name)'" }
        foreach ($item in Get-ChildItem $m.FullName -Force) {
            if ($moduleTop -notcontains $item.Name.ToLowerInvariant() -and $item.Extension -ne ".new") {
                Warn $item.FullName "unknown item in a module folder (expected $($moduleTop[0..8] -join ', '))"
            }
        }
        Check-Assets (Join-Path $m.FullName "assets") $false
        # Vendored copy edited here: the module's repo is where it should change (tools\module.ps1 update keeps a changed file and writes <file>.new)
        $recordFile = Join-Path $m.FullName "module.files"
        if (Test-Path $recordFile) {
            foreach ($line in [IO.File]::ReadAllLines($recordFile, $utf8)) {
                if ($line -notmatch '^([0-9a-f]{64})\s+(.+)$') { continue }
                $copy = Join-Path $m.FullName $Matches[2]
                if (-not (Test-VendorHeaderFile $copy) -or -not (Test-Path $copy)) { continue }
                if ((Get-TextHash (Remove-VendorHeaderText ([IO.File]::ReadAllText($copy, $utf8)))) -ne $Matches[1]) {
                    Warn $copy "vendored copy of module-$($m.Name) differs from module.files: change it in that repo, or keep it as a local change on purpose"
                }
            }
        }
    }
}

# ---------------------------------------------------------------- third_party/
function Read-Meta([string]$dir) {
    $meta = @{}
    foreach ($line in [IO.File]::ReadAllLines((Join-Path $dir "mealkit.txt"), $utf8)) {
        if ($line -match '^\s*#' -or $line.Trim() -eq "") { continue }
        if ($line -match '^\s*([A-Za-z][A-Za-z0-9]*)\s+(.*?)\s*$') { $meta[$Matches[1]] = $Matches[2] }
    }
    return $meta
}

function Check-ThirdParty([string]$root, [bool]$game) {
    if (-not (Test-Path $root)) { return }
    $engineLibs = @(Get-ChildItem (Join-Path $engine "third_party") -Directory | ForEach-Object { $_.Name.ToLowerInvariant() })
    foreach ($d in Get-ChildItem $root -Directory) {
        if (-not $game -and $sdkFolders -contains $d.Name) { continue }
        if ($game -and $engineLibs -contains $d.Name.ToLowerInvariant()) {
            Err $d.FullName "the engine already has this library (third_party/$($d.Name) in the engine) - do not add it again"
            continue
        }
        if (-not (Test-Path (Join-Path $d.FullName "mealkit.txt"))) {
            Err $d.FullName "mealkit.txt is missing (name, version, license, licenseFile, source, usedIn, kept)"
            continue
        }
        $meta = Read-Meta $d.FullName
        foreach ($key in "version", "license", "source") {
            if (-not $meta.ContainsKey($key) -or $meta[$key] -eq "") { Err (Join-Path $d.FullName "mealkit.txt") "missing '$key'" }
        }
        $licenseFile = if ($meta.ContainsKey("licenseFile")) { $meta["licenseFile"] } else { "LICENSE" }
        if (-not (Test-Path (Join-Path $d.FullName $licenseFile))) { Err $d.FullName "license file '$licenseFile' is missing" }
        if ($meta.ContainsKey("license") -and $licenses -notcontains $meta["license"]) {
            Err (Join-Path $d.FullName "mealkit.txt") "license '$($meta['license'])' is not on the allowed list ($($licenses -join ', '))"
        }
    }
}
Check-ThirdParty (Join-Path $Project "third_party") (-not $isEngine)

# ---------------------------------------------------------------- Asset path case
# Asset references must match the file name's case exactly: Windows finds "Models/Crate.glb" anyway, Linux/macOS (case-sensitive) don't.
# Asset paths as the engine resolves them (platform/Paths.h assetFilePath): relative to assets/, "modules/<name>/<kind>/..." → modules/<name>/assets/<kind>/...
$assetFiles = @{} # lower-case asset path → actual
function Add-AssetFiles([string]$root, [string]$prefix) {
    if (-not (Test-Path $root)) { return }
    foreach ($f in Get-ChildItem -Path $root -Recurse -File) {
        $rel = $prefix + $f.FullName.Substring($root.Length + 1).Replace("\", "/")
        $assetFiles[$rel.ToLowerInvariant()] = $rel
    }
}
Add-AssetFiles (Join-Path $Project "assets") ""
if (Test-Path (Join-Path $Project "modules")) {
    foreach ($m in Get-ChildItem -Path (Join-Path $Project "modules") -Directory) { Add-AssetFiles (Join-Path $m.FullName "assets") "modules/$($m.Name)/" }
}
$assetExts = @($kinds.Values | ForEach-Object { $_ } | ForEach-Object { $_.TrimStart(".") } | Sort-Object -Unique)
$refPattern = "[A-Za-z0-9_./-]+\.(?:" + ($assetExts -join "|") + ")(?![A-Za-z0-9_])"
$textExts = @(".scene", ".prefab", ".ui", ".table", ".tuning", ".bindings", ".events", ".feedback", ".anim", ".cutscene", ".dialogue", ".cpp", ".h", ".hpp")
$scanRoots = @("assets", "source", "sim", "view", "app", "modules") | ForEach-Object { Join-Path $Project $_ } | Where-Object { Test-Path $_ }
foreach ($root in $scanRoots) {
    foreach ($f in Get-ChildItem -Path $root -Recurse -File | Where-Object { $textExts -contains $_.Extension.ToLowerInvariant() }) {
        $text = [IO.File]::ReadAllText($f.FullName, $utf8)
        $reported = @{}
        foreach ($match in [regex]::Matches($text, $refPattern)) {
            $ref = $match.Value
            if ($ref.StartsWith("assets/")) { $ref = $ref.Substring(7) }
            $actual = $assetFiles[$ref.ToLowerInvariant()]
            if ($actual -and $actual -cne $ref -and -not $reported.ContainsKey($ref)) {
                $reported[$ref] = $true
                Err $f.FullName "'$ref' differs in case from the file '$actual' (case-sensitive file systems on Linux/macOS won't find it)"
            }
        }
    }
}

foreach ($w in $warnings) { Write-Host $w -ForegroundColor Yellow }
foreach ($e in $errors) { Write-Host $e -ForegroundColor Red }
if ($errors.Count) {
    Write-Host "FAIL layout: $($errors.Count) error(s), $($warnings.Count) warning(s) in $Project (rules: docs/CODING_MODEL.md, project folder layout)" -ForegroundColor Red
    exit 1
}
Write-Host "OK layout: $Project ($($warnings.Count) warning(s))"
exit 0
