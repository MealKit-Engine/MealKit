# Kept for existing docs and habits: pulls mkrender into third_party/mkrender through tools/update_tool.ps1 (see there).
#   pwsh -NoProfile -File tools/update_mkrender.ps1 [-From <checkout>] [-Ref <tag or commit>]
param(
    [string]$From = "",
    [string]$Ref = "HEAD"
)
& (Join-Path $PSScriptRoot "update_tool.ps1") mkrender -From $From -Ref $Ref
exit $LASTEXITCODE
