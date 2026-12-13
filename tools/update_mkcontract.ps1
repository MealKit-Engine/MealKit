# Kept for existing docs and habits: pulls mkcontract into third_party/mkcontract through tools/update_tool.ps1 (see there).
#   pwsh -NoProfile -File tools/update_mkcontract.ps1 [-From <checkout>] [-Ref <tag or commit>]
param(
    [string]$From = "",
    [string]$Ref = "HEAD"
)
& (Join-Path $PSScriptRoot "update_tool.ps1") mkcontract -From $From -Ref $Ref
exit $LASTEXITCODE
