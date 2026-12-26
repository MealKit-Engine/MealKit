# Copies the trimmed Steam Audio source (the HRTF of mealkit_hrtf) into third_party/steamaudio. Run by hand when the version changes; no build runs it.
#   pwsh -NoProfile -File tools/update_steamaudio.ps1 -From <steam-audio folder> -Deps <folder> -Flatc <flatc program>
#     -From   the unpacked source of a Steam Audio release (has core/ and LICENSE.md)
#     -Deps   a folder with pffft/, mysofa/, zlib/ and fb/ (FlatBuffers), each unpacked at the commit core/build/dependencies.json names
#     -Flatc  flatc built from that same fb/ folder: its output is committed, so a build of the engine runs no code generator
# Every source file stays as Valve and the libraries published it, except one line of FlatBuffers and one of float4.h (below). CMakeLists.txt, README.md, mealkit.txt and ours/ are written by hand and are not touched.
# LICENSE is put together from the license files here. Afterwards: update version, README.md and mealkit.txt, then run tools/gen_notices.ps1.
param(
    [Parameter(Mandatory)][string]$From,
    [Parameter(Mandatory)][string]$Deps,
    [Parameter(Mandatory)][string]$Flatc
)
$ErrorActionPreference = "Stop"
$to = Join-Path (Split-Path -Parent $PSScriptRoot) "third_party/steamaudio"
$src = Join-Path $From "core/src/core"
$utf8 = New-Object System.Text.UTF8Encoding $false
foreach ($d in $src, "$From/LICENSE.md", "$From/core/THIRDPARTY.md", "$From/core/data/hrtf/cipic_124.sofa", $Flatc, "$Deps/pffft/LICENSE.txt", "$Deps/mysofa/LICENSE", "$Deps/zlib/zlib.h",
    "$Deps/zlib/zconf.h", "$Deps/fb/include/flatbuffers/flatbuffers.h") { if (-not (Test-Path $d)) { throw "$d not found" } }

foreach ($d in "core", "generated", "deps", "data") {
    $old = Join-Path $to $d
    if (Test-Path $old) { Remove-Item -Recurse -Force $old }
}
function Copy-Files([string]$dir, [string]$into, [string[]]$names) {
    New-Item -ItemType Directory -Force $into | Out-Null
    foreach ($n in $names) { Copy-Item (Join-Path $dir $n) $into }
}

# --- core: all headers, and the sources a build without IPP, FFTS, Embree, OpenCL and AVX uses ---
# hrtf.cpp holds the built-in table (19 MB of text, 5 MB in the program): ours/Table.cpp stands in for it. library.cpp looks for a phonon.dll and
# defines the delay-load hooks of the whole program; nothing calls it here
$leaveOut = "^(embree_|opencl_|radeonrays_|tan_|ipp_|ffts_|vdsp_|float8|hrtf\.cpp|hrtf2sh\.cpp|library\.cpp|octree_probes\.cpp|pch\.cpp|docs\.h)"
$names = Get-ChildItem $src -File | Where-Object {
    $_.Extension -eq ".fbs" -or ($_.Extension -eq ".h" -and $_.Name -ne "docs.h") -or ($_.Extension -eq ".cpp" -and $_.Name -notmatch $leaveOut)
} | ForEach-Object { $_.Name }
Copy-Files $src "$to/core" $names
Copy-Files "$src/sh" "$to/core/sh" @("spherical_harmonics.cc", "spherical_harmonics.h")

# clang-cl has these operators for __m128 built in and refuses them
$file = "$to/core/float4.h"
$text = [IO.File]::ReadAllText($file).Replace("`r`n", "`n")
$old = "#if defined(IPL_OS_WINDOWS)`n"
if (-not $text.Contains($old)) { throw "float4.h isn't as expected: is the change still needed?" }
[IO.File]::WriteAllText($file, $text.Replace($old, "#if defined(IPL_OS_WINDOWS) && !defined(__clang__) // MealKit: clang-cl has these operators built in and refuses them`n"), $utf8)

# --- generated: flatc's headers and the version ---
New-Item -ItemType Directory -Force "$to/generated" | Out-Null
foreach ($fbs in (Get-ChildItem $src -Filter *.fbs)) {
    & $Flatc --cpp --scoped-enums --filename-suffix .fbs -o "$to/generated/" $fbs.FullName
    if ($LASTEXITCODE -ne 0) { throw "flatc failed on $($fbs.Name)" }
}
$cmake = [IO.File]::ReadAllText((Join-Path $From "core/CMakeLists.txt"))
if ($cmake -notmatch 'project\(Phonon VERSION (\d+)\.(\d+)\.(\d+)') { throw "no version in core/CMakeLists.txt" }
$version = [IO.File]::ReadAllText("$src/phonon_version.h.in").Replace("@PROJECT_VERSION_MAJOR@", $Matches[1]).Replace("@PROJECT_VERSION_MINOR@", $Matches[2]).Replace("@PROJECT_VERSION_PATCH@", $Matches[3])
[IO.File]::WriteAllText("$to/generated/phonon_version.h", $version, $utf8)

# --- deps ---
Copy-Files "$Deps/pffft" "$to/deps/pffft" @("pffft.c", "pffft.h", "pffft_common.c", "pffft_priv_impl.h", "LICENSE.txt")
Copy-Files "$Deps/pffft/simd" "$to/deps/pffft/simd" @("pf_float.h", "pf_sse1_float.h", "pf_neon_float.h", "pf_altivec_float.h", "pf_scalar_float.h")
foreach ($part in "hdf", "hrtf", "resampler") {
    Copy-Files "$Deps/mysofa/src/$part" "$to/deps/libmysofa/$part" (Get-ChildItem "$Deps/mysofa/src/$part" -File | Where-Object { $_.Extension -in ".c", ".h" } | ForEach-Object { $_.Name })
}
Copy-Files "$Deps/mysofa" "$to/deps/libmysofa" @("LICENSE")
Copy-Files "$Deps/zlib" "$to/deps/zlib" @("adler32.c", "crc32.c", "inffast.c", "inflate.c", "inftrees.c", "zutil.c",
    "crc32.h", "gzguts.h", "inffast.h", "inffixed.h", "inflate.h", "inftrees.h", "zlib.h", "zconf.h", "zutil.h", "LICENSE") # only unpacking
Copy-Files "$Deps/fb/include/flatbuffers" "$to/deps/flatbuffers/flatbuffers" @("base.h", "flatbuffers.h", "stl_emulation.h")
# This operator assigns a class that can't be copied; nobody calls it, and newer clang refuses it
$file = "$to/deps/flatbuffers/flatbuffers/flatbuffers.h"
$text = [IO.File]::ReadAllText($file).Replace("`r`n", "`n")
$old = "    TableKeyComparator &operator=(const TableKeyComparator &other) {`n      buf_ = other.buf_;`n      return *this;`n    }`n"
if (-not $text.Contains($old)) { throw "TableKeyComparator::operator= isn't as expected: is the change still needed?" }
$new = "    TableKeyComparator &operator=(const TableKeyComparator &other) = delete; // MealKit: assigned a class that can't be copied, which newer clang refuses`n"
[IO.File]::WriteAllText($file, $text.Replace($old, $new), $utf8)

# --- data: the measured ears a game copies to assets/hrtf ---
Copy-Files (Join-Path $From "core/data/hrtf") "$to/data" @("cipic_124.sofa")

# --- LICENSE: everything a game that links it has to show ---
function Read-Text([string]$file) { return [IO.File]::ReadAllText($file).Replace("`r`n", "`n").Trim() }
$third = Read-Text (Join-Path $From "core/THIRDPARTY.md")
if ($third -notmatch '(?s)## CIPIC HRTF Database\s+(.*?)\n## ') { throw "no CIPIC notice in THIRDPARTY.md" }
$cipic = $Matches[1].Trim()
function Head-Comment([string]$file) { # the first comments of a file, up to the first line of code
    if ((Read-Text $file) -notmatch '(?s)^((?:/\*.*?\*/\s*)+)') { throw "no license comment in $file" }
    return $Matches[1].Trim()
}
$parts = @(
    @("Steam Audio (Copyright 2017-2023 Valve Corporation), Google Spherical Harmonics Library (Copyright 2015 Google Inc.) and FlatBuffers (Copyright 2014 Google Inc.)", (Read-Text (Join-Path $From "LICENSE.md"))),
    @("PFFFT", (Read-Text "$Deps/pffft/LICENSE.txt")),
    @("libmysofa", (Read-Text "$Deps/mysofa/LICENSE")),
    @("kdtree (in libmysofa)", (Head-Comment "$Deps/mysofa/src/hrtf/kdtree.c")),
    @("Speex resampler (in libmysofa)", (Head-Comment "$Deps/mysofa/src/resampler/speex_resampler.c")),
    @("Speex headers (in libmysofa)", (Head-Comment "$Deps/mysofa/src/resampler/arch.h")),
    @("zlib", (Read-Text "$Deps/zlib/LICENSE")),
    @("CIPIC HRTF Database (data/cipic_124.sofa)", $cipic)
)
$text = ($parts | ForEach-Object { "$($_[0])`n$('-' * 78)`n$($_[1])" }) -join "`n`n`n"
[IO.File]::WriteAllText("$to/LICENSE", $text + "`n", $utf8)
Write-Host "third_party/steamaudio written. Now: README.md, mealkit.txt, tools/gen_notices.ps1"
