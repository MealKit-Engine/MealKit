# Where the repositories around the engine are: beside it, or in a group folder of the workspace (modules/, samples/,
# tools/, web/). Dot-sourced.
#   Get-WorkspaceRepo $workspace "module-render"  -> <workspace>/module-render or <workspace>/modules/module-render
# A repository found nowhere gives the path beside the engine, so the caller's "is it there" test and messages stay simple.
function Get-WorkspaceRepo([string]$workspace, [string]$name) {
    $beside = Join-Path $workspace $name
    if (Test-Path $beside) { return $beside }
    foreach ($group in "modules", "samples", "tools", "web") {
        $dir = Join-Path (Join-Path $workspace $group) $name
        if (Test-Path $dir) { return $dir }
    }
    return $beside
}
