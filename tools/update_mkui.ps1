# Kept for existing docs and habits: pulls mkui into third_party/mkui through tools/update_tool.ps1 (see there).
#   pwsh -NoProfile -File tools/update_mkui.ps1 [-From <checkout>] [-Ref <tag or commit>]
param(
    [string]$From = "",
    [string]$Ref = "HEAD"
)
& (Join-Path $PSScriptRoot "update_tool.ps1") mkui -From $From -Ref $Ref
exit $LASTEXITCODE
