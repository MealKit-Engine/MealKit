# Builds a game for Xcode's iOS Simulator, installs it there and starts it. On a Mac with Apple silicon.
#   pwsh tools/ios_simulator.ps1                                the sandbox sample (in the engine's folder)
#   pwsh tools/ios_simulator.ps1 -Project ~/MyGame              a game project
#   -Game coop          which game, when the folder builds more than one
#   -Device "iPad"      a simulated device whose name contains this (default: the one that is running, else the newest iPhone)
#   -NoBuild            start what was built last
#   -DebugUi            with the debug windows (F1, or four fingers on the screen)
#   -GameArgs "--frames","600"   for the game
# Needs Xcode with an iOS simulator (Xcode > Settings > Components), the Vulkan SDK, CMake and Ninja. The first build takes longest: it
# also builds the game for the Mac, which packs the assets.
param(
    [string]$Project = "",
    [string]$Game = "",
    [string]$Device = "",
    [switch]$NoBuild,
    [switch]$DebugUi,
    [string[]]$GameArgs = @()
)
$ErrorActionPreference = "Stop"
$engine = Split-Path -Parent $PSScriptRoot
function Fail([string]$message) { Write-Host "[MealKit] $message" -ForegroundColor Red; exit 1 }
if (-not $IsMacOS) { Fail "the iOS Simulator runs only on a Mac" }
if (-not $Project) { $Project = $engine }
$Project = (Resolve-Path $Project).Path.TrimEnd("/")
& xcrun --sdk iphonesimulator --show-sdk-path *> $null
if ($LASTEXITCODE -ne 0 -and (Test-Path "/Applications/Xcode.app")) {
    $env:DEVELOPER_DIR = "/Applications/Xcode.app/Contents/Developer" # the Command Line Tools are the Mac's default: Xcode for this run only
    & xcrun --sdk iphonesimulator --show-sdk-path *> $null
}
if ($LASTEXITCODE -ne 0) { Fail "no iOS SDK: install Xcode from the App Store and start it once" }

if (-not $Game -and $Project -eq $engine) { $Game = "sandbox" }
if (-not $NoBuild) {
    $env:MEALKIT_PHONE_DEBUG_UI = if ($DebugUi) { "1" } else { "0" }
    $target = if ($Game) { "${Game}_export" } else { "game_export" }
    & (Join-Path $PSScriptRoot "build.ps1") -Project $Project -Config IosSimulator -Target $target
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
$home1 = if ($Project -eq $engine -and $Game) { Join-Path (Join-Path $engine "samples") $Game } else { $Project }
$apps = @(Get-ChildItem (Join-Path $home1 "export/ios-simulator") -Directory -Filter "*.app" -ErrorAction SilentlyContinue |
    Where-Object { -not $Game -or $_.Name -eq "$Game.app" } | Sort-Object LastWriteTime)
if (-not $apps.Count) { Fail "no .app in $home1/export/ios-simulator" }
$app = $apps[-1].FullName

# A device: the running one, else the last in the list of the newest iOS
$list = (& xcrun simctl list devices available --json | Out-String | ConvertFrom-Json).devices
$devices = @(foreach ($runtime in $list.PSObject.Properties) {
        if ($runtime.Name -notmatch 'SimRuntime\.iOS-(\d+)-(\d+)') { continue }
        $version = [version]"$($Matches[1]).$($Matches[2])"
        foreach ($d in $runtime.Value) { [pscustomobject]@{ Name = $d.name; Id = $d.udid; State = $d.state; Version = $version } }
    })
if (-not $devices.Count) { Fail "Xcode has no iOS simulator yet: Xcode > Settings > Components, or run: xcodebuild -downloadPlatform iOS" }
$fitting = @($devices | Where-Object { -not $Device -or $_.Name -like "*$Device*" })
if (-not $fitting.Count) { Fail "no simulated device named '$Device'. There are: $(($devices.Name | Sort-Object -Unique) -join ', ')" }
$chosen = $fitting | Where-Object { $_.State -eq "Booted" } | Select-Object -First 1
if (-not $chosen) { $chosen = $fitting | Where-Object { $Device -or $_.Name -like "iPhone*" } | Sort-Object Version, Name | Select-Object -Last 1 }
if (-not $chosen) { $chosen = $fitting[-1] }
Write-Host "[MealKit] $($chosen.Name), iOS $($chosen.Version)"
if ($chosen.State -ne "Booted") { & xcrun simctl boot $chosen.Id }
& xcrun simctl bootstatus $chosen.Id | Out-Null
if (-not $env:CI) { & open -a Simulator }
& xcrun simctl install $chosen.Id $app
if ($LASTEXITCODE -ne 0) { Fail "the Simulator did not take $app" }
$id = (& /usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" (Join-Path $app "Info.plist")).Trim()
Write-Host "[MealKit] Running $id. Its log follows; Ctrl+C ends the game."
& xcrun simctl launch --console-pty --terminate-running-process $chosen.Id $id @GameArgs
exit $LASTEXITCODE
