# Shared MealKit build script for the engine repository and game projects, on every OS (Windows PowerShell 5.1 and PowerShell 7).
# Windows calls it through build.bat -> tools\build_project.bat; Linux/macOS run it with pwsh (build.ps1 in the project folder).
#   build.ps1 -Project <project folder> [-Config Release|Debug|Profile|Export|Editor|...]
#   Build trees are <project>/build/<os>/<Config> (os = windows, linux, macos; tools/build_dirs.ps1), exports <project>/export/<os>/<name>.
#     Release   shipping game in <project>/build/<os>/Release/bin (engine linked statically)
#     Debug     Debug (D3D12 debug layer on)
#     Profile   Release + Tracy profiling (connect with the Tracy profiler app)
#     Export    Release game only, collected into <project>/export/<os>/<name>
#     HeadlessOnly  Windows: the Linux/macOS CI build (core + headless targets only, clang-cl) in <project>/build/<os>/HeadlessOnly/bin
#     ClangCL   Windows: Release built with clang-cl in <project>/build/<os>/ClangCL/bin (determinism comparison with MSVC, not shipped)
#     Vulkan    Release game with the Vulkan RHI backend in <project>/build/<os>/Vulkan/bin (backend comparison, not shipped on Windows)
#     VulkanEditor  editor build with the Vulkan backend in <project>/build/<os>/VulkanEditor/bin (like Editor)
#     VulkanExport  Export with the Vulkan backend (Linux: the same as Export)
#     WebGPU / WebGPUEditor / WebGPUExport  Linux: Release, editor and export builds with the WebGPU backend (Dawn)
#     WindowsExport  Linux: Export for Windows x64 (DirectX 12), cross-compiled with clang-cl and the SDK xwin unpacks
#                  (cmake/toolchains/windows-clang-cl.cmake) into <project>/export/windows/<name>
#     WebExport  Linux: the browser export (Emscripten from ~/.local/share/MealKit/tools/emsdk or $env:EMSDK) into <project>/export/web/<name>
#     WebHeadless  Linux: headless game + tests as wasm (same toolchain) in <project>/build/<os>/WebHeadless/bin; run the .js with node
#                  (determinism comparison between the browser and desktop builds)
#     AndroidHeadless  Linux: headless game + tests for Android arm64 (NDK from $env:ANDROID_NDK_HOME, $env:ANDROID_HOME/ndk or
#                  ~/.local/share/MealKit/tools/android-sdk/ndk; cmake/toolchains/android-ndk.cmake) in <project>/build/<os>/AndroidHeadless/bin;
#                  push them with adb and run them on a device (determinism comparison between Android and desktop builds)
#     AndroidExport  Linux: the game for Android arm64 (Vulkan) as an APK, export/android/<name>.apk (same NDK; plus the SDK's
#                  build-tools and platform beside the NDK and a JDK, cmake/AndroidApk.cmake); install it with adb install -r
#     IosSimulator  Mac with Xcode: the game for Xcode's iOS Simulator, export/ios-simulator/<name>.app (cmake/toolchains/ios.cmake,
#                  cmake/IosApp.cmake). tools/ios_simulator.ps1 builds, installs and starts it in one go
#     IosExport  Mac with Xcode: the game for iPhone and iPad, export/ios/<name>.app; a device takes it once it is signed (cmake/IosApp.cmake)
# Environment: MEALKIT_MKRENDER_DIR / MEALKIT_MKAUDIO_DIR build against a local MkRender / MkAudio checkout instead of third_party
#              MEALKIT_LTO=1 or 0  link-time optimization in Release on or off (default: off with MSVC, whose links it makes minutes longer; exports always
#              have it; set it before the build tree is made)
#              MEALKIT_PREBUILT=0  compile an installed engine from source instead of using its built libraries (slower to build, optimized across the engine and the game)
#              MEALKIT_SCCACHE=1  Windows: compile through sccache when it is installed (set it before the build tree is made)
#     profile:<name>  the configuration (and for an export the output folder) written in <project>/profiles/<name>.profile (docs/DECISIONS.md 2026-11-23 "Build profiles")
#     Presets   Release plus every engine preset (engine repository: also <sample>_solo.exe without net and <sample>_noaudio.exe without audio, docs/ENGINE_MODULES.md "Presets")
#     EOS       Release with the EOS online backend (build/<os>/EOS, needs third_party/eos)
#     Headless  Linux/macOS: headless game + tests in <project>/build/<os>/Headless/bin
#     LibsRelease / LibsExport / LibsHeadless (Linux)  engine repository: the libraries tools\package_engine.ps1 puts into the engine package, so a game's Release,
#               Export and Headless builds with an installed engine compile only the game (cmake/MealKitLibs.cmake)
#     Sanitize  with memory checkers, for test runs (MkQA "Memory check"), in <project>/build/<os>/Sanitize/bin: Linux/macOS the
#               headless game + tests with AddressSanitizer and UndefinedBehaviorSanitizer, Windows everything with AddressSanitizer
#     Coverage  Linux/macOS: the headless game with clang line counters, for MkQA --coverage, in <project>/build/<os>/Coverage/bin
#     Linux: every configuration but Headless builds the X11 front end with the Vulkan backend (Editor = VulkanEditor, Release = the Linux game exe)
#     Editor    editor build in <project>/build/<os>/Editor/bin:
#                 engine repository: mealkit.dll + MkEditor.exe + sample game DLL
#                 game project:      <name>_game.dll only (builds the engine editor first if needed)
# Windows uses MSVC (vcvars64 from vswhere); Linux/macOS use clang/clang++ unless CC/CXX are set. Generator is always Ninja.
param(
    [Parameter(Mandatory = $true)][string]$Project,
    [string]$Config = "Release",
    [string[]]$Target = @() # cmake --build --target (default: everything, Export: game_export)
)
$ErrorActionPreference = "Stop"
$onWindows = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
$projectDir = (Resolve-Path $Project).Path.TrimEnd("\", "/")
$engineDir = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path.TrimEnd("\", "/")
. (Join-Path $PSScriptRoot "build_dirs.ps1")
. (Join-Path $PSScriptRoot "build_deps.ps1") # code page and header-dependency safety, so every caller of this script is protected (docs/CHANGELOG.md "Build traps")
. (Join-Path $PSScriptRoot "build_lock.ps1")

function Fail([string]$message) {
    Write-Host "[MealKit] $message"
    Restore-BuildCodePage
    exit 1
}
# Runs a native command and stops on failure (PowerShell 5.1 doesn't stop on native exit codes)
function Invoke-Native([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    $code = $LASTEXITCODE # Restore-BuildCodePage runs a program too, and a failed build then ended with 0
    if ($code -ne 0) { Restore-BuildCodePage; exit $code }
}
# The build of an export: its output is shown as it comes, and what the cook left out is kept for the end (Show-LeftOut)
$script:leftOut = @()
function Invoke-ExportBuild([string[]]$arguments) {
    & cmake @arguments | ForEach-Object {
        if ($_ -match 'Cook: (.+) names (assets/.+), which nothing else references - not packed') { $script:leftOut += "$($Matches[2])  (named in $($Matches[1]))" }
        Write-Host $_
    }
    $code = $LASTEXITCODE
    if ($code -ne 0) { Restore-BuildCodePage; exit $code }
}
function Show-LeftOut {
    if (-not $script:leftOut.Count) { return }
    Write-Host "[MealKit] WARNING: the game's code names $($script:leftOut.Count) file(s) that are not in the export:" -ForegroundColor Yellow
    foreach ($line in $script:leftOut) { Write-Host "  $line" -ForegroundColor Yellow }
    Write-Host "  If the game uses them, add them to packInclude in Project Settings (mealkit.project) and export again." -ForegroundColor Yellow
}
# Runs this script again for another configuration (engine editor build, Release for cooking)
function Invoke-Self([string]$dir, [string]$config, [string]$failMessage) {
    $shell = (Get-Process -Id $PID).Path # the same PowerShell (5.1 or 7)
    & $shell -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath -Project $dir -Config $config
    if ($LASTEXITCODE -ne 0) { Fail $failMessage }
}

# A build profile (profiles/<name>.profile, "config", "output" and "platform" lines) names the configuration and the folder an export goes to
$exportOut = ""
if ($Config -like "profile:*") {
    $profileName = $Config.Substring(8)
    $profileFile = Join-Path (Join-Path $projectDir "profiles") "$profileName.profile"
    if ($profileName -notmatch '^[A-Za-z0-9_.-]+$' -or -not (Test-Path $profileFile)) { Fail "build profile '$profileName' not found: $profileFile" }
    $Config = ""
    $profilePlatform = ""
    foreach ($line in Get-Content $profileFile -Encoding UTF8) {
        if ($line -match '^\s*config\s*[= ]\s*(\S+)\s*$') { $Config = $Matches[1] }
        elseif ($line -match '^\s*output\s*[= ]\s*(.+?)\s*$') { $exportOut = $Matches[1] }
        elseif ($line -match '^\s*platform\s*[= ]\s*(\S+)\s*$') { $profilePlatform = $Matches[1] }
    }
    # No cross builds: a profile for another OS stops here instead of building this OS's exe into its folder
    if ($profilePlatform) {
        $hostOs = if ($onWindows) { "windows" } elseif ($IsMacOS) { "macos" } else { "linux" }
        if ($profilePlatform -ne $hostOs) { Fail "build profile '$profileName' builds on $profilePlatform (this PC: $hostOs)" }
    }
    if (-not $Config -or $Config -like "profile:*") { Fail "build profile '$profileName' has no valid config line" }
    if ($exportOut -and $Config -notin @("Export", "VulkanExport", "WebGPUExport", "WebExport")) { Fail "build profile '$profileName': output is only for Export, VulkanExport, WebGPUExport and WebExport" }
    if ($exportOut) {
        if (-not [IO.Path]::IsPathRooted($exportOut)) { $exportOut = Join-Path $projectDir $exportOut }
        $exportOut = $exportOut.Replace("\", "/")
    }
}

$exportConfigs = @("Export", "VulkanExport", "WebGPUExport", "WindowsExport", "WebExport", "AndroidExport", "IosSimulator", "IosExport")
$buildType = $Config
$buildName = $Config
$extra = @()
$isEditor = $false
switch ($Config) {
    "Release" {}
    "Debug" {}
    "Profile" { $buildType = "Release"; $extra = @("-DMEALKIT_PROFILE=ON") }
    "Export" {
        $buildType = "Release"
        $extra = @("-DMEALKIT_DEBUG_UI=OFF", "-DMEALKIT_LIVE=OFF")
        if ($Target.Count -eq 0) { $Target = @("game_export") }
    }
    "VulkanExport" {
        $buildType = "Release"
        $extra = @("-DMEALKIT_RHI=Vulkan", "-DMEALKIT_DEBUG_UI=OFF", "-DMEALKIT_LIVE=OFF")
        if ($Target.Count -eq 0) { $Target = @("game_export") }
    }
    "WebGPUExport" {
        $buildType = "Release"
        $extra = @("-DMEALKIT_RHI=WebGPU", "-DMEALKIT_DEBUG_UI=OFF", "-DMEALKIT_LIVE=OFF")
        if ($Target.Count -eq 0) { $Target = @("game_export") }
    }
    "WindowsExport" {
        $buildType = "Release"
        $extra = @("-DMEALKIT_DEBUG_UI=OFF", "-DMEALKIT_LIVE=OFF") # the toolchain file below makes it the Windows build
        if ($Target.Count -eq 0) { $Target = @("game_export") }
    }
    "WebExport" {
        $buildType = "Release"
        $extra = @("-DMEALKIT_DEBUG_UI=OFF", "-DMEALKIT_LIVE=OFF") # the toolchain file below makes it the browser build
        # Voice chat captures on an AudioWorklet, which needs shared memory and a cross-origin isolated page (cmake/MealKit.cmake
        # MEALKIT_WEB_AUDIO_WORKLET): on when the project's code includes mealkit/voice/; MEALKIT_WEB_AUDIO_WORKLET=0|1 decides otherwise
        $worklet = $env:MEALKIT_WEB_AUDIO_WORKLET
        if (-not $worklet) {
            $usesVoice = Get-ChildItem -Path $projectDir -Recurse -File -Include *.cpp, *.h, *.hpp -ErrorAction SilentlyContinue |
                Where-Object { $_.FullName -notmatch '[\\/](build|export|third_party)[\\/]' } |
                Select-String -Pattern 'mealkit/voice/' -List | Select-Object -First 1
            $worklet = if ($usesVoice) { "1" } else { "0" }
        }
        if ($worklet -eq "1") { $extra += "-DMEALKIT_WEB_AUDIO_WORKLET=ON"; Write-Host "[MealKit] voice: browser sound on an AudioWorklet (serve the export with COOP/COEP headers)" }
        if ($Target.Count -eq 0) { $Target = @("game_export") }
    }
    "WebHeadless" { $buildType = "Release"; $extra = @("-DMEALKIT_FORCE_HEADLESS_ONLY=ON") } # toolchain below
    "AndroidHeadless" { $buildType = "Release"; $extra = @("-DMEALKIT_FORCE_HEADLESS_ONLY=ON") } # toolchain below
    "AndroidExport" {
        $buildType = "Release"
        $extra = @("-DMEALKIT_DEBUG_UI=OFF", "-DMEALKIT_LIVE=OFF") # the toolchain file below makes it the Android build
        $extra += "-DMEALKIT_PHONE_DEBUG_UI=$(if ($env:MEALKIT_PHONE_DEBUG_UI -eq '1') { 'ON' } else { 'OFF' })"
        if ($Target.Count -eq 0) { $Target = @("game_export") }
    }
    { $_ -in @("IosSimulator", "IosExport") } {
        $buildType = "Release"
        $extra = @("-DMEALKIT_DEBUG_UI=OFF", "-DMEALKIT_LIVE=OFF") # the toolchain file below makes it the iOS build
        $extra += "-DMEALKIT_PHONE_DEBUG_UI=$(if ($env:MEALKIT_PHONE_DEBUG_UI -eq '1') { 'ON' } else { 'OFF' })"
        if ($Target.Count -eq 0) { $Target = @("game_export") }
    }
    # The engine's libraries as an installed engine ships them (cmake/MealKitLibs.cmake): the engine side of a game's Release,
    # Export and (Linux) Headless builds
    { $_ -in @("LibsRelease", "LibsExport", "LibsHeadless") } {
        if ($projectDir -ne $engineDir) { Fail "$Config is built in the engine repository" }
        # MSVC: without debug info in the objects, which made the Windows package 468 MB. Crash reports keep the engine's function names, not its lines
        $buildType = "Release"
        $extra = @("-DMEALKIT_LIBS=ON", "-DMEALKIT_LTO=OFF", "-DMEALKIT_SYMBOLS=$(if ($onWindows) { 'OFF' } else { 'ON' })", "-DMEALKIT_ONLINE=None")
        if ($Config -eq "LibsHeadless" -and $onWindows) { Fail "LibsHeadless is built on Linux (on Windows the headless game is part of Release)" }
        if ($Config -eq "LibsExport") { $extra += @("-DMEALKIT_DEBUG_UI=OFF", "-DMEALKIT_LIVE=OFF") }
        if ($Target.Count -eq 0) { $Target = @("mealkit_libs") }
    }
    "ClangCL" { $buildType = "Release" }
    "Vulkan" { $buildType = "Release"; $extra = @("-DMEALKIT_RHI=Vulkan") }
    "EOS" { $buildType = "Release"; $extra = @("-DMEALKIT_ONLINE=EOS") }
    "Presets" { $buildType = "Release"; $extra = @("-DMEALKIT_EXTRA_PRESETS=solo;standard/audio") }
    "Headless" { $buildType = "Release" }
    "Sanitize" {
        $buildType = "RelWithDebInfo" # no link-time optimization, and call stacks with lines
        $extra = @("-DMEALKIT_SANITIZE=ON")
        if (-not $onWindows) { $extra += "-DMEALKIT_FORCE_HEADLESS_ONLY=ON" }
    }
    "Coverage" { # line counters in the headless game, for MkQA --coverage
        if ($onWindows) { Fail "Coverage is built with clang on Linux and macOS" }
        $buildType = "RelWithDebInfo"
        $flags = "-fprofile-instr-generate -fcoverage-mapping"
        $extra = @("-DMEALKIT_FORCE_HEADLESS_ONLY=ON", "-DCMAKE_C_FLAGS=$flags", "-DCMAKE_CXX_FLAGS=$flags", "-DCMAKE_EXE_LINKER_FLAGS=-fprofile-instr-generate", "-DCMAKE_SHARED_LINKER_FLAGS=-fprofile-instr-generate")
    }
    "HeadlessOnly" { $buildType = "Release"; $extra = @("-DMEALKIT_FORCE_HEADLESS_ONLY=ON") }
    "VulkanEditor" { $buildType = "RelWithDebInfo"; $extra = @("-DMEALKIT_BUILD_KIND=Editor", "-DMEALKIT_RHI=Vulkan"); $isEditor = $true }
    "WebGPU" { $buildType = "Release"; $extra = @("-DMEALKIT_RHI=WebGPU") } # Linux: Dawn (MkRender's WebGPU backend)
    "WebGPUEditor" { $buildType = "RelWithDebInfo"; $extra = @("-DMEALKIT_BUILD_KIND=Editor", "-DMEALKIT_RHI=WebGPU"); $isEditor = $true }
    "Editor" { $buildType = "RelWithDebInfo"; $extra = @("-DMEALKIT_BUILD_KIND=Editor"); $isEditor = $true }
    default { Fail "unknown configuration '$Config' (Release, Debug, Profile, Export, VulkanExport, WebGPUExport, WindowsExport, WebExport, profile:<name>, Editor, ClangCL, Vulkan, VulkanEditor, WebGPU, WebGPUEditor, EOS, Presets, Headless, Sanitize, Coverage, HeadlessOnly, WebHeadless, AndroidHeadless, AndroidExport, IosSimulator, IosExport, LibsRelease, LibsExport, LibsHeadless)" }
}

if ($onWindows) {
    # MSVC environment (vcvars64) unless this shell already has one
    if (-not $env:VSCMD_VER) {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
        if (-not (Test-Path $vswhere)) { Fail "vswhere.exe not found. Install Visual Studio 2022 or Build Tools with C++." }
        $vsDir = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if (-not $vsDir) { Fail "MSVC x64 tools not found." }
        $vcvars = Join-Path $vsDir "VC\Auxiliary\Build\vcvars64.bat"
        foreach ($line in (cmd /c "`"$vcvars`" >nul 2>nul && set")) {
            $eq = $line.IndexOf("=")
            if ($eq -gt 0) { [Environment]::SetEnvironmentVariable($line.Substring(0, $eq), $line.Substring($eq + 1), "Process") }
        }
        if (-not $env:VSCMD_VER) { Fail "vcvars64.bat failed: $vcvars" }
    }
    if ($Config -eq "ClangCL" -or $Config -eq "HeadlessOnly") {
        # clang-cl: PATH, then any Visual Studio (including previews) with the "C++ Clang tools" component
        $clang = (Get-Command clang-cl -ErrorAction SilentlyContinue | Select-Object -First 1).Source
        if (-not $clang) {
            $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
            foreach ($dir in (& $vswhere -all -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Llvm.Clang -property installationPath)) {
                $candidate = Join-Path $dir "VC\Tools\Llvm\x64\bin\clang-cl.exe"
                if (-not $clang -and (Test-Path $candidate)) { $clang = $candidate }
            }
        }
        if (-not $clang) { Fail "clang-cl not found. Install the `"C++ Clang tools for Windows`" Visual Studio component." }
        $extra += @("-DCMAKE_C_COMPILER=$clang", "-DCMAKE_CXX_COMPILER=$clang")
    }
} else {
    if ($Config -eq "ClangCL") { Fail "ClangCL is a Windows configuration (clang is already the compiler here)" }
    $emscripten = $Config -in @("WebExport", "WebHeadless")
    if ($emscripten) {
        # Emscripten: emcc through its CMake toolchain file (the compilers come from there, not CC/CXX)
        if (-not $IsLinux) { Fail "$Config is built on Linux for now" }
        $emsdk = if ($env:EMSDK) { $env:EMSDK } else { Join-Path $HOME ".local/share/MealKit/tools/emsdk" }
        $toolchain = Join-Path $emsdk "upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
        if (-not (Test-Path $toolchain)) { Fail "no Emscripten at $emsdk (git clone https://github.com/emscripten-core/emsdk there, then ./emsdk install latest and ./emsdk activate latest)" }
        if (-not $env:EM_CONFIG -and (Test-Path (Join-Path $emsdk ".emscripten"))) { $env:EM_CONFIG = Join-Path $emsdk ".emscripten" }
        $extra += "-DCMAKE_TOOLCHAIN_FILE=$toolchain"
        # Build tools (SimCheck, StringCheck, SoundNames) are wasm too and run under node: emsdk's own when none is on PATH
        $node = Get-ChildItem (Join-Path $emsdk "node/*/bin/node") -ErrorAction SilentlyContinue | Select-Object -Last 1
        if (-not (Get-Command node -ErrorAction SilentlyContinue) -and $node) { $extra += "-DCMAKE_CROSSCOMPILING_EMULATOR=$($node.FullName)" }
    } elseif ($Config -eq "WindowsExport") {
        if (-not $IsLinux) { Fail "WindowsExport cross-compiles on Linux (on Windows use Export)" }
        $extra += "-DCMAKE_TOOLCHAIN_FILE=$engineDir/cmake/toolchains/windows-clang-cl.cmake"
        # SimCheck and the other build tools: the Linux ones of the Release build made below for cooking
        $env:MEALKIT_HOST_TOOLS = Join-Path (Get-NewBuildDir $projectDir "Release") "tools"
    } elseif ($Config -in @("AndroidHeadless", "AndroidExport")) {
        if (-not $IsLinux) { Fail "$Config cross-compiles on Linux for now" }
        $ndk = $env:ANDROID_NDK_HOME
        if (-not $ndk) {
            $sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { Join-Path $HOME ".local/share/MealKit/tools/android-sdk" }
            $ndk = Get-ChildItem (Join-Path $sdk "ndk") -Directory -ErrorAction SilentlyContinue |
                Sort-Object { [version]($_.Name -replace '[^0-9.].*$', '') } | Select-Object -Last 1 | ForEach-Object { $_.FullName }
        }
        if (-not $ndk -or -not (Test-Path (Join-Path $ndk "build/cmake/android.toolchain.cmake"))) {
            Fail "no Android NDK (set ANDROID_NDK_HOME, or unpack one into ~/.local/share/MealKit/tools/android-sdk/ndk/<version>)"
        }
        $extra += @("-DCMAKE_TOOLCHAIN_FILE=$engineDir/cmake/toolchains/android-ndk.cmake", "-DMEALKIT_ANDROID_NDK=$ndk")
        # SimCheck and the other build tools: the Linux ones of the Headless build (AndroidExport: the Release build that cooks) made below
        $env:MEALKIT_HOST_TOOLS = Join-Path (Get-NewBuildDir $projectDir $(if ($Config -eq "AndroidExport") { "Release" } else { "Headless" })) "tools"
    } elseif ($Config -in @("IosSimulator", "IosExport")) {
        if (-not $IsMacOS) { Fail "$Config needs a Mac with Xcode" }
        $sdk = if ($Config -eq "IosSimulator") { "iphonesimulator" } else { "iphoneos" }
        & xcrun --sdk $sdk --show-sdk-path *> $null
        if ($LASTEXITCODE -ne 0) { Fail "no iOS SDK: install Xcode from the App Store, start it once, then run: sudo xcode-select -s /Applications/Xcode.app" }
        $extra += @("-DCMAKE_TOOLCHAIN_FILE=$engineDir/cmake/toolchains/ios.cmake", "-DMEALKIT_IOS_SIMULATOR=$(if ($Config -eq 'IosSimulator') { 'ON' } else { 'OFF' })")
        # SimCheck and the other build tools: the Mac ones of the Release build made below for cooking
        $env:MEALKIT_HOST_TOOLS = Join-Path (Get-NewBuildDir $projectDir "Release") "tools"
    } elseif ($Config -notin @("Headless", "HeadlessOnly", "Sanitize", "Coverage", "LibsHeadless")) { # every other configuration is a front end build here (Release, Export ... = the Linux game exe)
        if ($IsMacOS) {
            if ($Config -match "Editor") { Fail "${Config}: the macOS front end is the game only for now (no editor)" }
            $extra += "-DMEALKIT_MACOS_FRONTEND=ON" # Cocoa window + Vulkan on MoltenVK (the Vulkan SDK: set VULKAN_SDK)
        } else {
            $extra += "-DMEALKIT_LINUX_FRONTEND=ON"
        }
    }
    $cross = $emscripten -or $Config -in @("WindowsExport", "AndroidHeadless", "AndroidExport", "IosSimulator", "IosExport") # the compilers come from the toolchain file
    if (-not $cross -and -not $env:CC) { $extra += "-DCMAKE_C_COMPILER=clang" }
    if (-not $cross -and -not $env:CXX) { $extra += "-DCMAKE_CXX_COMPILER=clang++" }
}

# Always passed, so a tree configured with a checkout goes back to third_party when the variable is gone
foreach ($local in @("MEALKIT_MKRENDER_DIR", "MEALKIT_MKAUDIO_DIR")) {
    $extra += "-D$local=$([Environment]::GetEnvironmentVariable($local))"
}

# MSVC: compile through sccache (cmake/MealKit.cmake MEALKIT_SCCACHE). An Editor tree is configured once, so set it before the tree is made
$extra += "-DMEALKIT_SCCACHE=$(if ($env:MEALKIT_SCCACHE -eq '1') { 'ON' } else { 'OFF' })"

# The console's code page must be the one CMake detects msvc_deps_prefix in (Windows only; a UTF-8 console loses every header dependency)
Set-BuildCodePage

# Compiled objects shared between cloud machines (tools/build_cache.sh; does nothing without a shared folder)
if ($IsLinux) { & bash (Join-Path $PSScriptRoot "build_cache.sh") restore }

# The engine repository builds its reference samples: fetch the ones samples.lock pins and samples/ lacks (tools\sample.ps1 sync), so a
# first build after cloning never meets a missing folder. A sample that is there is left alone (tools\sample.ps1 status compares it).
$sampleLock = Join-Path $engineDir "samples.lock"
if ($projectDir -eq $engineDir -and (Test-Path $sampleLock)) {
    $missingSamples = @(Get-Content $sampleLock | Where-Object { $_ -match '^sample\s+(\S+)' } | ForEach-Object { $Matches[1] } |
        Where-Object { -not (Test-Path (Join-Path (Join-Path $engineDir "samples") $_)) })
    if ($missingSamples.Count -gt 0) {
        Write-Host "[MealKit] Fetching the locked samples: $($missingSamples -join ', ')"
        $shell = (Get-Process -Id $PID).Path
        & $shell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "sample.ps1") sync @missingSamples
        if ($LASTEXITCODE -ne 0) { Fail "could not fetch the samples (tools\sample.ps1 sync)" }
    }
}

# A game project's editor build links against the engine editor build (mealkit.dll). Bring it up to date first.
# An installed engine (MkManager, tools\package_engine.ps1 writes INSTALLED) ships that build ready-made and isn't rebuilt.
$installedEngine = Test-Path (Join-Path $engineDir "INSTALLED")
if ($isEditor -and $installedEngine -and $Config -ne "Editor") { Fail "An installed engine ships only the Editor build; $Config needs the engine repository." }
if ($isEditor -and $projectDir -ne $engineDir -and -not $installedEngine) {
    Invoke-Self $engineDir $Config "Engine editor build failed. If MkEditor is running and the engine changed, close it and build again."
}
# Export cooks the assets with the development Release exe (game/Cook.h), so bring that up to date first. Only what the export runs
# (game_cook, or <name>_cook for -Target <name>_export), not the headless programs and tests. In this process: -File takes no list of targets
if ($Config -in $exportConfigs) {
    & $PSCommandPath -Project $projectDir -Config Release -Target @($Target | ForEach-Object { $_ -replace '_export$', '_cook' })
    if ($LASTEXITCODE -ne 0) { Fail "The Release build used for cooking failed." }
}
# The Android headless build runs the Linux build tools (MEALKIT_HOST_TOOLS above)
if ($Config -eq "AndroidHeadless") { Invoke-Self $projectDir "Headless" "The Linux Headless build (its build tools) failed." }

$buildDir = Get-NewBuildDir $projectDir $buildName
# A tree of the layout before build/<os>/ (build/<Config>) can't be moved (CMake keeps its absolute path): it's built anew once
$oldDir = Join-Path (Join-Path $projectDir "build") $buildName
if (-not (Test-Path $buildDir) -and (Test-Path (Join-Path $oldDir "CMakeCache.txt"))) {
    Write-Host "[MealKit] Building $buildName into $buildDir (build trees are per OS now). The old tree $oldDir can be deleted once this build works."
}
# One build per tree at a time; a second one waits (tools/build_lock.ps1). A game's editor build also holds the engine's editor tree so
# nothing rewrites the library it links against. The engine's lock always comes first, so two builds can't wait for each other.
$locks = @()
try {
    if ($isEditor -and $projectDir -ne $engineDir -and -not $installedEngine) { $locks += Wait-BuildLock (Get-NewBuildDir $engineDir $buildName) }
    $locks += Wait-BuildLock $buildDir

    # A tree configured under another path (a renamed mount or folder, case included on Linux) can't be reused: CMake and Ninja
    # keep absolute paths. It only holds generated files, so it is removed and built anew.
    $cache = Join-Path $buildDir "CMakeCache.txt"
    $made = if (Test-Path $cache) { Select-String -Path $cache -Pattern '^CMAKE_CACHEFILE_DIR:INTERNAL=(.+)$' | Select-Object -First 1 }
    if ($made) {
        $madeDir = $made.Matches[0].Groups[1].Value.TrimEnd('/')
        if ($madeDir -cne $buildDir.Replace("\", "/") -and -not (Test-Path -LiteralPath $madeDir)) {
            Write-Host "[MealKit] $buildDir was configured as $madeDir, which is gone: building it anew"
            # not the folder itself or last_build.log: a calling script may be writing that log
            Get-ChildItem -LiteralPath $buildDir -Force | Where-Object { $_.Name -ne "last_build.log" } | Remove-Item -Recurse -Force
        }
    }

    # Editor builds are rebuilt often (hot reload): configure only once, Ninja re-runs CMake when CMakeLists change.
    $configured = (Test-Path (Join-Path $buildDir "build.ninja")) -and (Test-Path (Join-Path $buildDir "CMakeCache.txt"))
    if (-not ($isEditor -and $configured)) {
        # Always set for an export (empty clears the value a previous profile left in the CMake cache)
        if ($Config -in $exportConfigs) { $extra += @("-DMEALKIT_EXPORT_DIR=$exportOut", "-DMEALKIT_LTO=ON") } # what ships is always optimized, whatever MEALKIT_LTO says
        Invoke-Native "cmake" (@("-S", $projectDir, "-B", $buildDir, "-G", "Ninja", "--no-warn-unused-cli", "-DCMAKE_BUILD_TYPE=$buildType",
                "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", "-DMEALKIT_ROOT=$engineDir") + $extra)
    }
    if (-not (Test-DepsPrefix $buildDir)) {
        Fail "the compiler output doesn't match msvc_deps_prefix in ${buildDir}: a build now would lose header dependencies. Delete CMakeFiles\rules.ninja and CMakeCache.txt there to reconfigure."
    }
    $buildArgs = @("--build", $buildDir)
    if ($Target.Count) { $buildArgs += @("--target") + $Target }
    if ($Target -match "_export$") { Invoke-ExportBuild $buildArgs } else { Invoke-Native "cmake" $buildArgs }
    # Objects that lost their header dependencies (stale after a header or class layout change) are deleted and rebuilt once
    $zeroDeps = @(Get-ZeroDepObjects $buildDir)
    if ($zeroDeps.Count) {
        Write-Host "[MealKit] $($zeroDeps.Count) object(s) have no recorded header dependencies; deleting them and rebuilding:"
        foreach ($obj in $zeroDeps) {
            Write-Host "  $obj"
            Remove-Item -Force (Join-Path $buildDir $obj) -ErrorAction SilentlyContinue
        }
        Invoke-Native "cmake" $buildArgs
        $zeroDeps = @(Get-ZeroDepObjects $buildDir)
        if ($zeroDeps.Count) { Fail "still no header dependencies after rebuilding: $($zeroDeps -join ', ')" }
    }
    Restore-BuildCodePage
    # clangd and VS Code read build/compile_commands.json (.clangd, .vscode/settings.json): the Editor tree of this OS, which has every source
    if ($Config -eq "Editor") {
        $commands = Join-Path $buildDir "compile_commands.json"
        if (Test-Path $commands) { Copy-Item $commands (Join-Path (Join-Path $projectDir "build") "compile_commands.json") -Force }
    }
} finally {
    foreach ($lock in $locks) { $lock.Dispose() }
}
if ($IsLinux) { & bash (Join-Path $PSScriptRoot "build_cache.sh") auto }
if ($Config -in $exportConfigs) {
    $exportOs = switch ($Config) { "WebExport" { "web" } "WindowsExport" { "windows" } "AndroidExport" { "android" } "IosSimulator" { "ios-simulator" } "IosExport" { "ios" } default { $MealKitBuildOs } }
    Write-Host "[MealKit] Export OK: $(if ($exportOut) { $exportOut } else { Join-Path (Join-Path $projectDir 'export') $exportOs })"
    Show-LeftOut
} else {
    Write-Host "[MealKit] Build OK: $(Join-Path $buildDir 'bin')"
}
exit 0
