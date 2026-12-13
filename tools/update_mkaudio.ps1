# Kept for existing docs and habits: pulls mkaudio into third_party/mkaudio through tools/update_tool.ps1 (see there).
#   pwsh -NoProfile -File tools/update_mkaudio.ps1 [-From <checkout>] [-Ref <tag or commit>]
param(
    [string]$From = "",
    [string]$Ref = "HEAD"
)
& (Join-Path $PSScriptRoot "update_tool.ps1") mkaudio -From $From -Ref $Ref
exit $LASTEXITCODE
