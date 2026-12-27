# Pulls a suite library from its own repo into the engine's third_party/<name>/ (docs/CODING_MODEL.md "Placing external libraries").
#   pwsh -NoProfile -File tools/update_tool.ps1 <name> [-From <checkout>] [-Ref <tag or commit>]
#     name: mkaudio (MkAudio), mkcontract (MealKit-Contract), mkfx (MkFx), mkkit (MkKit), mkrender (MkRender), mkui (MkUI)
# - -From defaults to the checkout in the workspace (tools/<repo> or beside the engine); -Ref defaults to HEAD.
# - Extracts -Ref with git archive, so files being edited in the checkout don't come in. What's pulled: CMakeLists.txt, include/, src/,
#   LICENSE, and for mkrender shaders/ and cmake/ when present (tests, CI, docs and the repo's own third_party stay there).
#   mkkit runs the kit's own tools/vendor.ps1 instead.
# - Sets version in third_party/<name>/mealkit.txt to "<tag, or CMake version+commit> (<commit>)" and runs tools/gen_notices.ps1.
# While editing a library and the engine together, don't pull: point CMake at the checkout with MEALKIT_<NAME>_DIR
# (e.g. -DMEALKIT_MKAUDIO_DIR=<workspace>/tools/MkAudio); when done, tag the library repo and pull it with this script.
# The old update_<name>.ps1 scripts call this one.
param(
    [Parameter(Mandatory = $true, Position = 0)][ValidateSet("mkaudio", "mkcontract", "mkfx", "mkkit", "mkrender", "mkui")][string]$Name,
    [string]$From = "",
    [string]$Ref = "HEAD"
)
$ErrorActionPreference = "Stop"
$onWindows = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
$engine = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "workspace_repo.ps1")
$repoName = @{ mkaudio = "MkAudio"; mkcontract = "MealKit-Contract"; mkfx = "MkFx"; mkkit = "MkKit"; mkrender = "MkRender"; mkui = "MkUI" }[$Name]
if (-not $From) { $From = Get-WorkspaceRepo (Split-Path -Parent $engine) $repoName }
if (-not (Test-Path (Join-Path $From ".git"))) { throw "no $repoName checkout at $From (pass -From)" }
$From = (Resolve-Path $From).Path
$target = Join-Path (Join-Path $engine "third_party") $Name
$meta = Join-Path $target "mealkit.txt"
$utf8 = New-Object System.Text.UTF8Encoding $false

# git whose stderr may say "no" (untagged commit, missing path): kept out of PowerShell's error stream on Windows PowerShell too
function Invoke-GitQuiet([string[]]$gitArgs) {
    if ($onWindows) { return (& cmd /c "git -C `"$From`" $($gitArgs -join ' ') 2>nul") }
    return (& git -C $From @gitArgs 2>$null)
}

$text = [IO.File]::ReadAllText($meta, $utf8) # kept: the extraction replaces the whole folder
if ($Name -eq "mkkit") {
    & (Join-Path $From "tools/vendor.ps1") -To $target -Ref $Ref
    $stamp = [IO.File]::ReadAllText((Join-Path $target "VERSION.txt"), $utf8)
    if ($stamp -notmatch '^mkkit (\S+ \(\w+\))') { throw "unexpected VERSION.txt: $stamp" }
    $versionLine = $Matches[1]
} else {
    $commit = Invoke-GitQuiet @("rev-parse", "--short", "$Ref^{commit}")
    if ($LASTEXITCODE -ne 0 -or -not $commit) { throw "not a git commit in ${From}: $Ref (fetch it there first)" }
    $commit = "$commit".Trim()
    $tag = Invoke-GitQuiet @("describe", "--tags", "--exact-match", $commit)
    if ($LASTEXITCODE -ne 0) { $tag = "" }
    $cmake = (& git -C $From show "${commit}:CMakeLists.txt") -join "`n"
    if ($cmake -notmatch "project\($Name VERSION ([0-9.]+)") { throw "CMakeLists.txt has no project($Name VERSION ...)" }
    $version = if ($tag) { "$tag".Trim() } else { "v$($Matches[1])+$commit" }
    $versionLine = "$version ($commit)"

    $paths = @("CMakeLists.txt", "include", "src", "LICENSE")
    if ($Name -eq "mkrender") {
        foreach ($extra in "shaders", "cmake") { # cmake/: build-time scripts (WgslHeader.cmake: WebGPU shaders)
            Invoke-GitQuiet @("cat-file", "-e", "${commit}:$extra") | Out-Null
            if ($LASTEXITCODE -eq 0) { $paths += $extra }
        }
    }

    # Extract into a temp folder, then replace the target folder except mealkit.txt
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("$Name-" + [guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory $tmp | Out-Null
    try {
        $tar = Join-Path $tmp "src.tar"
        & git -C $From archive --format=tar -o $tar $commit @paths
        if ($LASTEXITCODE -ne 0) { throw "git archive failed" }
        & $(if ($onWindows) { Join-Path $env:SystemRoot "System32\tar.exe" } else { "tar" }) -xf $tar -C $tmp # Windows tar (Git's tar reads C: paths as hosts)
        if ($LASTEXITCODE -ne 0) { throw "tar failed" }
        Remove-Item $tar
        New-Item -ItemType Directory -Force $target | Out-Null
        Get-ChildItem $target | Where-Object { $_.Name -ne "mealkit.txt" } | Remove-Item -Recurse -Force
        Get-ChildItem $tmp | Copy-Item -Destination $target -Recurse -Force
    } finally {
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    }
}

$text = [regex]::Replace($text, '(?m)^version .*$', "version $versionLine")
[IO.File]::WriteAllText($meta, $text, $utf8)
Write-Host "third_party/$Name <- $From $versionLine"
$ps = if ($onWindows) { "powershell" } else { "pwsh" }
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "gen_notices.ps1")
exit $LASTEXITCODE
