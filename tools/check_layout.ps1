# Project folder layout check (docs/CODING_MODEL.md "Project folder layout", "Placing external libraries").
#   powershell -ExecutionPolicy Bypass -File tools\check_layout.ps1 [-Project <folder>]    default is the engine repo (sample project)
# The rules are in engine/tools/LayoutCheck.cpp (mealkit_layoutcheck, built with every engine configuration): Export and the editor run
# that exe directly, and this script finds the newest built one and forwards to it, so check.ps1, CI and the documented command keep working.
# Output: "error: <path>: <message>" / "warning: <path>: <message>" lines, then "OK layout ..." or "FAIL layout ...". Exit code 1 on errors.
param(
    [string]$Project = ""
)
$ErrorActionPreference = "Stop"
$engine = (Resolve-Path (Split-Path -Parent $PSScriptRoot)).Path
. (Join-Path $PSScriptRoot "build_dirs.ps1")

$exe = Find-EngineTool $engine "mealkit_layoutcheck" "LayoutCheck.cpp"
if (-not $exe) {
    Write-Host "FAIL layout: mealkit_layoutcheck is not built yet (build any engine configuration, e.g. build.bat Editor)" -ForegroundColor Red
    exit 1
}

$arguments = @("--engine", $engine)
if ($Project -ne "") { $arguments += @("--project", (Resolve-Path $Project).Path) }
& $exe @arguments
exit $LASTEXITCODE
