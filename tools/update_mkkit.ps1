# Kept for existing docs and habits: pulls mkkit into third_party/mkkit through tools/update_tool.ps1 (see there).
#   pwsh -NoProfile -File tools/update_mkkit.ps1 [-From <checkout>] [-Ref <tag or commit>]
param(
    [string]$From = "",
    [string]$Ref = "HEAD"
)
& (Join-Path $PSScriptRoot "update_tool.ps1") mkkit -From $From -Ref $Ref
exit $LASTEXITCODE
