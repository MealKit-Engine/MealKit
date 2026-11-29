# Compares two PNGs pixel by pixel (image comparison between backends, check.ps1 "Vulkan = DX12"). They must be the same size.
#   powershell -ExecutionPolicy Bypass -File tools\compare_images.ps1 -A a.png -B b.png [-Threshold 2] [-MaxBadPercent 0.1] [-MaxDiff 16] [-IgnoreBottom 0] [-DiffOut d.png]
# Exit code 1 if pixels with channel difference over Threshold exceed MaxBadPercent (%), or the largest difference exceeds MaxDiff.
# IgnoreBottom: excludes that many bottom rows (places that differ per run, like the fps text in the editor status bar).
# DiffOut: writes a difference image if they differ (A darkened, pixels over the threshold in red. Graphics regression tests).
# The comparison is engine/tools/ImageCompare.cpp (mealkit_imagecompare, built with every engine configuration; check.ps1 runs it directly):
# this script finds the newest built one and forwards to it.
param(
    [Parameter(Mandatory)] [string]$A,
    [Parameter(Mandatory)] [string]$B,
    [int]$Threshold = 2,
    [double]$MaxBadPercent = 0.1,
    [int]$MaxDiff = 16,
    [int]$IgnoreBottom = 0,
    [string]$DiffOut = ""
)
$ErrorActionPreference = "Stop"
$engine = (Resolve-Path (Split-Path -Parent $PSScriptRoot)).Path
. (Join-Path $PSScriptRoot "build_dirs.ps1")

$exe = Find-EngineTool $engine "mealkit_imagecompare" "ImageCompare.cpp"
if (-not $exe) {
    Write-Host "error: mealkit_imagecompare is not built yet (build any engine configuration, e.g. build.bat Editor)" -ForegroundColor Red
    exit 2
}
$inv = [Globalization.CultureInfo]::InvariantCulture
$arguments = @((Resolve-Path $A).Path, (Resolve-Path $B).Path, "--threshold", $Threshold, "--max-bad-percent", $MaxBadPercent.ToString($inv),
    "--max-diff", $MaxDiff, "--ignore-bottom", $IgnoreBottom)
if ($DiffOut) { $arguments += @("--diff-out", [IO.Path]::GetFullPath($DiffOut)) }
& $exe @arguments
exit $LASTEXITCODE
