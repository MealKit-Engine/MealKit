# The notices of an exported game name the author and licence of its VRM avatars (tools/gen_notices.ps1 -Project). Called by check.ps1, prepush.ps1 and CI.
#   powershell -ExecutionPolicy Bypass -File tools\check_avatar_notices.ps1          exit code 1 on problems
# Makes a project folder with small made-up avatar files (no model is kept in the repository for this) and reads what gen_notices writes for it
$ErrorActionPreference = "Stop"
$utf8 = New-Object System.Text.UTF8Encoding $false
$shell = (Get-Process -Id $PID).Path
$temp = Join-Path ([IO.Path]::GetTempPath()) "mealkit_avatar_notices_$PID"
$models = Join-Path $temp "assets/models"
New-Item -ItemType Directory -Force $models | Out-Null

# A .glb with only its JSON chunk
function Write-Glb([string]$path, [string]$json) {
    $bytes = $utf8.GetBytes($json + (" " * ((4 - $utf8.GetByteCount($json) % 4) % 4)))
    $write = New-Object IO.BinaryWriter([IO.File]::Create($path))
    try {
        $write.Write([uint32]0x46546C67); $write.Write([uint32]2); $write.Write([uint32](20 + $bytes.Length))
        $write.Write([uint32]$bytes.Length); $write.Write([uint32]0x4E4F534A); $write.Write($bytes)
    } finally { $write.Dispose() }
}

$failed = @()
try {
    Write-Glb (Join-Path $models "new.vrm") '{"extensions":{"VRMC_vrm":{"meta":{"name":"Avatar New","authors":["First Maker","Second Maker"],"licenseUrl":"https://vrm.dev/licenses/1.0/","contactInformation":"private@example.com"}}}}'
    Write-Glb (Join-Path $models "old.vrm") '{"extensions":{"VRM":{"meta":{"title":"Avatar Old","author":"Old Maker","licenseName":"CC_BY"}}}}'
    Write-Glb (Join-Path $models "plain.glb") '{"asset":{"version":"2.0"}}'
    [IO.File]::WriteAllText((Join-Path $models "broken.vrm"), "not a model at all, and long enough to read", $utf8)
    [IO.File]::WriteAllText((Join-Path $temp "pack.txt"), "content 0`nasset models/old.vrm`n", $utf8)

    function Notices([string[]]$more) {
        $out = Join-Path $temp "notices.txt"
        & $shell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "gen_notices.ps1") -Project $temp -Out $out @more | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "gen_notices.ps1 failed (exit code $LASTEXITCODE)" }
        return [IO.File]::ReadAllText($out, $utf8)
    }

    $all = Notices @()
    foreach ($want in "Avatar: Avatar New", "Author: First Maker, Second Maker", "License URL: https://vrm.dev/licenses/1.0/",
                      "Avatar: Avatar Old", "Author: Old Maker", "License: CC_BY") {
        if (-not $all.Contains($want)) { $failed += "missing: $want" }
    }
    foreach ($unwanted in "private@example.com", "plain.glb", "broken.vrm") {
        if ($all.Contains($unwanted)) { $failed += "should not be there: $unwanted" }
    }
    $packed = Notices @("-Pack", (Join-Path $temp "pack.txt"))
    if (-not $packed.Contains("Avatar: Avatar Old")) { $failed += "with -Pack: the packed avatar is missing" }
    if ($packed.Contains("Avatar New")) { $failed += "with -Pack: an avatar that wasn't packed is listed" }
} finally {
    Remove-Item $temp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failed) {
    $failed | ForEach-Object { Write-Host $_ -ForegroundColor Red }
    exit 1
}
Write-Host "OK avatar notices"
exit 0
