# Upgrade test (docs/ROADMAP.md "1.0 checklist" Q3): projects made with published releases move to this engine.
#   pwsh tools/upgrade_test.ps1                      the release everyone has and the newest preview, arena template
#   ... -Templates arena,empty                       other templates
#   ... -Index <file or URL>                         another release list (default: MealKit-Releases index.json on GitHub)
#   ... -Cache <folder>                              where downloaded packages are kept (default: MealKit/releases in the user's cache)
#   ... -Work <folder> [-Keep]                       where the projects are made (default: a temporary folder; removed unless -Keep)
# For each release: download its engine package (checked against the index's sha256), make a project with that package's own new_project.ps1, build
# it with that engine and record a 4 player match. Then run this engine's upgrade_project.ps1 on it (nothing else), build it, play the recording
# made before the upgrade to its last tick (the results may differ: docs/CONTRACTS.md keeps them only within one simulation version), and record and
# replay a 4 player match with the upgraded build (the hashes must match).
# Needs the network (packages from GitHub, the release's samples from their repos). Takes about 15 minutes on 4 cores and about 3 GB of disk.
# Logs: build/upgrade-test/. Exit code 1 if anything fails.
param(
    [string]$Index = "https://raw.githubusercontent.com/MealKit-Engine/MealKit-Releases/main/index.json",
    [string[]]$Templates = @("arena"),
    [string]$Cache = "",
    [string]$Work = "",
    [int]$Ticks = 900,
    [switch]$Keep
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue" # Windows PowerShell 5.1 downloads many times slower with the progress bar
$root = (Resolve-Path (Split-Path -Parent $PSScriptRoot)).Path
$ps = (Get-Process -Id $PID).Path
$onWindows = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
$exeExt = if ($onWindows) { ".exe" } else { "" }
$platform = if ($onWindows) { "windows-x64" } else { "linux-x64" }
if (-not $onWindows -and (& uname -s) -ne "Linux") { Write-Host "SKIP: releases have Windows and Linux packages only"; exit 0 }
$players = 4
$buildOs = if ($onWindows) { "windows" } else { "linux" }

if (-not $Cache) {
    $base = if ($env:LOCALAPPDATA) { $env:LOCALAPPDATA } elseif ($env:XDG_CACHE_HOME) { $env:XDG_CACHE_HOME } else { Join-Path $HOME ".cache" }
    $Cache = Join-Path $base "MealKit/releases"
}
$ownWork = -not $Work
if ($ownWork) { $Work = Join-Path ([IO.Path]::GetTempPath()) "mealkit-upgrade-$PID" }
$Work = [IO.Path]::GetFullPath($Work)
if ($Work.StartsWith($root + [IO.Path]::DirectorySeparatorChar)) { throw "-Work must be outside the engine folder" }
$logs = Join-Path $root "build/upgrade-test"
New-Item -ItemType Directory -Force $Cache, $Work, $logs | Out-Null
Get-ChildItem $logs -File | Remove-Item -Force

# ---------------------------------------------------------------- Which releases
if ($Index -match '^https?://') {
    $indexFile = Join-Path $Work "index.json"
    Invoke-WebRequest -Uri $Index -OutFile $indexFile -UseBasicParsing
} else { $indexFile = (Resolve-Path $Index).Path }
$list = Get-Content $indexFile -Raw | ConvertFrom-Json

function Get-Newest($entries) {
    return @($entries | Where-Object { $_.platform -eq $platform } | Sort-Object { [version]$_.version } -Descending)[0]
}
$everyone = Get-Newest $list.engines
if (-not $everyone) { throw "$Index lists no engine for $platform" }
$releases = @([pscustomobject]@{ Label = "everyone"; Entry = $everyone })
$preview = if ($list.preview) { Get-Newest $list.preview.engines } else { $null }
if ($preview -and [version]$preview.version -gt [version]$everyone.version) { $releases += [pscustomobject]@{ Label = "preview"; Entry = $preview } }
$version = (Get-Content (Join-Path $root "VERSION") -Raw).Trim()
Write-Host "Upgrade test to engine $version from: $(($releases | ForEach-Object { "$($_.Label) $($_.Entry.version)" }) -join ', ')"
if ($releases.Count -eq 1) { Write-Host "  (no preview is newer than everyone's release)" }

# ---------------------------------------------------------------- Steps
function Get-Tail([string]$log) { return (@(Get-Content $log -Tail 30 -ErrorAction SilentlyContinue) -join "`n") }

# Runs a PowerShell script in its own process, output to the log
function Invoke-Script([string]$log, [string]$script, [string[]]$arguments) {
    $ErrorActionPreference = "Continue" # warnings of the child arrive as errors on Windows PowerShell 5.1
    & $ps -NoProfile -ExecutionPolicy Bypass -File $script @arguments 2>&1 | ForEach-Object { "$_" } | Out-File -Encoding utf8 $log
    $code = $LASTEXITCODE
    if ($code -ne 0) { throw "$(Split-Path -Leaf $script) $($arguments -join ' ') failed ($code), ${log}:`n$(Get-Tail $log)" }
}

function Get-Package($entry) {
    $file = Join-Path $Cache ($entry.url -split "/")[-1]
    if (-not (Test-Path $file) -or (Get-FileHash $file -Algorithm SHA256).Hash -ine $entry.sha256) {
        Write-Host "  downloading $($entry.url)"
        Invoke-WebRequest -Uri $entry.url -OutFile "$file.part" -UseBasicParsing
        if ((Get-FileHash "$file.part" -Algorithm SHA256).Hash -ine $entry.sha256) { throw "$($entry.url) does not have the index's sha256" }
        Move-Item -Force "$file.part" $file
    }
    return $file
}

# Host and clients with bot input on this PC (like tools\record_replay.ps1); the host records the confirmed inputs and every tick's hash
function Record-Match([string]$exe, [string]$recording, [string]$logBase) {
    $probe = New-Object Net.Sockets.UdpClient 0
    $port = $probe.Client.LocalEndPoint.Port
    $probe.Close()
    $started = @()
    try {
        for ($i = 0; $i -lt $players; $i++) {
            $arguments = if ($i -eq 0) { "--host $port --local --players $players --auto-start $players --seed 7 --exit-tick $Ticks --record-inputs `"$recording`"" }
                         else { "--join 127.0.0.1:$port --threads $i --exit-tick $Ticks" }
            $p = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -NoNewWindow `
                -RedirectStandardOutput "$logBase.peer$i.log" -RedirectStandardError "$logBase.peer$i.err.log"
            $null = $p.Handle # Windows PowerShell 5.1 loses the exit code of a process whose handle was never asked for
            $started += $p
            if ($i -eq 0) { Start-Sleep -Milliseconds 500 }
        }
        foreach ($p in $started) { if (-not $p.WaitForExit(600000)) { throw "a peer did not finish, logs $logBase.peer*.log" } }
    } finally {
        foreach ($p in $started) { if (-not $p.HasExited) { $p.Kill() } }
    }
    $finals = @(for ($i = 0; $i -lt $players; $i++) {
            $final = @(Select-String -Path "$logBase.peer$i.log" -Pattern "^FINAL.*")
            if ($final.Count -eq 0) { throw "peer $i ended without its last tick:`n$(Get-Tail "$logBase.peer$i.log")`n$(Get-Tail "$logBase.peer$i.err.log")" }
            $final[-1].Line
        })
    if (@($finals | Sort-Object -Unique).Count -ne 1 -or $finals[0] -notmatch "desync=0" -or -not (Test-Path $recording)) {
        throw "the peers' match differs or was not recorded: $($finals -join ' | '), logs $logBase.peer*.log"
    }
}

# Plays a recording with the shipping exe; returns the REPLAY line. Exit 0 = the same hashes, 2 = other hashes, both after every tick
function Play-Replay([string]$exe, [string]$recording, [string]$log) {
    $ErrorActionPreference = "Continue" # warnings go to stderr
    & $exe --headless --replay-inputs $recording 2>&1 | ForEach-Object { "$_" } | Out-File -Encoding utf8 $log
    $code = $LASTEXITCODE
    $line = @(Select-String -Path $log -Pattern "^REPLAY (ok|DESYNC).* ticks=(\d+)")
    if (($code -ne 0 -and $code -ne 2) -or $line.Count -ne 1 -or [int]$line[0].Matches[0].Groups[2].Value -lt $Ticks) {
        throw "the replay did not play to its end (exit $code), ${log}:`n$(Get-Tail $log)"
    }
    return $line[0].Line.Trim()
}

function Test-Upgrade($release, [string]$template) {
    $entry = $release.Entry
    $name = "$($release.Label)-$($entry.version)-$template"
    $log = Join-Path $logs $name
    $folder = Join-Path $Work $name
    $old = Join-Path $folder "engine"
    $project = Join-Path $folder "games/UpgradeGame"
    if (Test-Path $folder) { Remove-Item -Recurse -Force $folder }
    New-Item -ItemType Directory -Force $old | Out-Null

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory((Get-Package $entry), $old)
    if (-not (Test-Path (Join-Path $old "tools/new_project.ps1"))) { throw "$($entry.url) has no tools/new_project.ps1" }

    Write-Host "  $name`: new project with $($entry.version)"
    Invoke-Script "$log.1-new.log" (Join-Path $old "tools/new_project.ps1") @("-Name", "UpgradeGame", "-Path", (Join-Path $folder "games"), "-Template", $template)
    # Linux: the headless build is enough to record, and quick
    $oldConfig = if ($onWindows) { "Release" } else { "Headless" }
    Write-Host "  $name`: build with $($entry.version) ($oldConfig) and record a match"
    Invoke-Script "$log.2-old-build.log" (Join-Path $project "build.ps1") @($oldConfig)
    $oldRecording = Join-Path $folder "before-upgrade.rec"
    Record-Match (Join-Path $project "build/$buildOs/$oldConfig/bin/UpgradeGame_headless$exeExt") $oldRecording "$log.3-old-match"
    Remove-Item -Recurse -Force (Join-Path $project "build")

    Write-Host "  $name`: upgrade to $version"
    Invoke-Script "$log.4-upgrade.log" (Join-Path $root "tools/upgrade_project.ps1") @("-Project", $project)
    Invoke-Script "$log.5-upgrade-again.log" (Join-Path $root "tools/upgrade_project.ps1") @("-Project", $project)
    if (-not (Select-String -Path "$log.5-upgrade-again.log" -Pattern "^Done: 0 change" -Quiet)) { throw "a second upgrade still changes the project, $log.5-upgrade-again.log" }

    Write-Host "  $name`: build the upgraded project (Release)"
    Invoke-Script "$log.6-build.log" (Join-Path $project "build.ps1") @("Release")
    $game = Join-Path $project "build/$buildOs/Release/bin/UpgradeGame$exeExt"
    if (-not (Test-Path $game)) { throw "$game was not built, $log.6-build.log" }
    $played = Play-Replay $game $oldRecording "$log.7-old-replay.log"
    Write-Host "  $name`: the recording from before the upgrade: $played"
    $newRecording = Join-Path $folder "after-upgrade.rec"
    Record-Match (Join-Path $project "build/$buildOs/Release/bin/UpgradeGame_headless$exeExt") $newRecording "$log.8-new-match"
    $played = Play-Replay $game $newRecording "$log.9-new-replay.log"
    if ($played -notmatch "^REPLAY ok") { throw "the upgraded build does not reproduce its own recording: $played" }
    Write-Host "  $name`: recorded after the upgrade: $played"
    if (-not $Keep) { Remove-Item -Recurse -Force $folder }
}

# ---------------------------------------------------------------- Run
$failed = 0
$total = 0
try {
    # A release's new_project.ps1 takes its sample from the sample's own repo; keep those clones with the packages
    if (-not $onWindows) { $env:XDG_CACHE_HOME = Join-Path $Cache "clones" }
    foreach ($release in $releases) {
        foreach ($template in ($Templates -join ",").Split(",")) {
            $total++
            $watch = [Diagnostics.Stopwatch]::StartNew()
            try {
                Test-Upgrade $release $template
                Write-Host ("PASS {0} {1} {2} ({3:N0}s)" -f $release.Label, $release.Entry.version, $template, $watch.Elapsed.TotalSeconds) -ForegroundColor Green
            } catch {
                $failed++
                Write-Host ("FAIL {0} {1} {2}: {3}" -f $release.Label, $release.Entry.version, $template, $_.Exception.Message) -ForegroundColor Red
            }
        }
    }
} finally {
    if ($ownWork -and -not $Keep) { Remove-Item -Recurse -Force $Work -ErrorAction SilentlyContinue }
}
if ($failed -gt 0) { Write-Host "Upgrade test: $failed of $total failed (logs in $logs)" -ForegroundColor Red; exit 1 }
Write-Host "Upgrade test PASS: $total project(s)" -ForegroundColor Green
exit 0
