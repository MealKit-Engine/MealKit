# Pulls the suite UI kit MkKit (separate repo) into the engine's third_party/mkkit/ (docs/CODING_MODEL.md "Placing external libraries").
#   powershell -ExecutionPolicy Bypass -File tools\update_mkkit.ps1 -From D:\MealKit-Engine\MkKit [-Ref v0.3.0]
# - The kit's own tools/vendor.ps1 extracts -Ref (tag/commit, default HEAD) with git archive, so files being edited in the checkout don't come in
# - Changes version in third_party/mkkit/mealkit.txt to "<tag or CMake version> (<commit>)" and runs tools\gen_notices.ps1
# While editing the kit and engine together, don't pull; point to the checkout with the CMake variable MEALKIT_MKKIT_DIR:
#   cmake ... -DMEALKIT_MKKIT_DIR=D:/MealKit-Engine/MkKit   (when done, tag the kit repo and pull it with this script)
param(
    [Parameter(Mandatory = $true)][string]$From,
    [string]$Ref = "HEAD"
)
$ErrorActionPreference = "Stop"
$engine = Split-Path -Parent $PSScriptRoot
$From = (Resolve-Path $From).Path
$target = Join-Path $engine "third_party/mkkit"
$meta = Join-Path $target "mealkit.txt"
$utf8 = New-Object System.Text.UTF8Encoding $false

$text = [IO.File]::ReadAllText($meta, $utf8) # the vendor script replaces the whole folder
& (Join-Path $From "tools/vendor.ps1") -To $target -Ref $Ref
$stamp = [IO.File]::ReadAllText((Join-Path $target "VERSION.txt"), $utf8)
if ($stamp -notmatch '^mkkit (\S+ \(\w+\))') { throw "unexpected VERSION.txt: $stamp" }
$text = [regex]::Replace($text, '(?m)^version .*$', "version $($Matches[1])")
[IO.File]::WriteAllText($meta, $text, $utf8)
$ps = if ($IsLinux -or $IsMacOS) { "pwsh" } else { "powershell" }
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "gen_notices.ps1")
exit $LASTEXITCODE
