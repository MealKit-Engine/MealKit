# Editor UI text check (docs/CODING_MODEL.md "Editor UI strings and languages"). Called by check.ps1.
#   powershell -ExecutionPolicy Bypass -File tools\check_strings.ps1          exit code 1 on problems
#   powershell -ExecutionPolicy Bypass -File tools\check_strings.ps1 -List    prints missing translations as "source = " lines (paste into ko.txt and fill in)
# - Whether all tr()/trl()/trf() sources in editor code, "###" names, and field descriptions/scene kind names declared by the engine (trData) are in engine/res/strings/ko.txt
# - Lines in ko.txt that aren't used anywhere
#   The other languages may lag (a missing line shows in English): for them this only prints how many lines are missing and unused
#   (tools/translation_status.ps1 covers every repository)
# - Whether translations' printf formats (%s, %u ...) match the source
# - Whether Korean strings remain in editor code (writing "i18n-ignore" on that line excludes it)
param(
    [switch]$List
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$utf8 = New-Object System.Text.UTF8Encoding $false
# Editor code: editor/ and every module's editor/ folder (docs/ENGINE_MODULES.md); data text: the kernel and the other module code
$editorDirs = @((Join-Path $root "editor/src"), (Join-Path $root "editor/include")) +
    @(Get-ChildItem (Join-Path $root "modules") -Directory | ForEach-Object { Join-Path $_.FullName "editor" } | Where-Object { Test-Path $_ })
$engineDirs = @((Join-Path $root "engine"), (Join-Path $root "modules"), (Join-Path $root "editor"))
function In-EditorDir([string]$path) { foreach ($d in $editorDirs) { if (($path.StartsWith($d + "\") -or $path.StartsWith($d + "/"))) { return $true } }; return $false }
$stringsDir = Join-Path $root "engine/res/strings"

$literal = '"((?:[^"\\]|\\.)*)"'
function Unescape-C([string]$s) {
    return [regex]::Replace($s, '\\(.)', { param($m) switch ($m.Groups[1].Value) { 'n' { "`n" } 't' { "`t" } default { $m.Groups[1].Value } } })
}
# The part before "##" is the translation key (same as translate in Strings.cpp)
function Key-Of([string]$s) {
    $i = $s.IndexOf("##")
    if ($i -ge 0) { return $s.Substring(0, $i) }
    return $s
}

$keys = [ordered]@{}   # key → first place it appeared (count with get_Count(): "Count" is a key too)
$problems = @()
$withSemicolon = New-Object System.Collections.Hashtable ([StringComparer]::Ordinal)
function Add-Key([string]$key, [string]$where) {
    if ($key -ne "" -and -not $keys.Contains($key)) { $keys[$key] = $where }
}

# 1) Editor code
foreach ($file in Get-ChildItem $editorDirs -File -Include *.cpp, *.h -Recurse) {
    $raw = [IO.File]::ReadAllText($file.FullName, $utf8)
    $name = $file.Name
    # Comments are ignored (line comments and after " // ")
    $text = [regex]::Replace($raw, '(?m)(^\s*//.*$| // .*$)', '')
    # Concatenated strings like tr("a" "b") count as one. trn("...") only marks text that tr() translates later (tables of labels)
    foreach ($m in [regex]::Matches($text, '\b(?:tr|trl|trf|trn)\(\s*((?:' + $literal + '\s*)+)')) {
        $joined = ([regex]::Matches($m.Groups[1].Value, $literal) | ForEach-Object { $_.Groups[1].Value }) -join ""
        Add-Key (Key-Of (Unescape-C $joined)) $name
    }
    # Window/popup name constants ("Scene Tree###Hierarchy"). If the front part is only a printf format ("%s (%u)###level"), there's nothing to translate
    foreach ($m in [regex]::Matches($text, $literal)) {
        if ($m.Groups[1].Value.Contains("###") -and -not $m.Groups[1].Value.StartsWith("#")) {
            $k = Key-Of (Unescape-C $m.Groups[1].Value)
            if (($k -replace '%[-+ #0]*\d*(?:\.\d+)?[hlzjt]*[diuxXfFeEgGcsp%]', '') -match '[A-Za-z]') { Add-Key $k $name }
        }
    }
    # Command table (EditorCommands.cpp): names in {"name", shortcut, ...} lines and fixed shortcut help lines {"what it does", "key"} are translated with tr(c.name)/tr(row[n])
    if ($name -eq "EditorCommands.cpp") {
        foreach ($m in [regex]::Matches($text, '\{\s*' + $literal + '(?:\s*,\s*' + $literal + '\s*\})?')) {
            Add-Key (Key-Of (Unescape-C $m.Groups[1].Value)) $name
            if ($m.Groups[2].Success) { Add-Key (Key-Of (Unescape-C $m.Groups[2].Value)) $name }
        }
    }
    # Build configuration table (BuildPanel.cpp kConfigs): {"config", "what it makes"}, the second is shown with tr(choice.what)
    if ($name -eq "BuildPanel.cpp") {
        $table = [regex]::Match($text, '(?s)kConfigs\[\]\s*=\s*\{(.*?)\n\};')
        foreach ($m in [regex]::Matches($table.Groups[1].Value, '\{\s*' + $literal + '\s*,\s*' + $literal + '\s*\}')) { Add-Key (Key-Of (Unescape-C $m.Groups[2].Value)) $name }
    }
    # Korean strings
    $lineNo = 0
    foreach ($line in $raw -split "`n") {
        $lineNo++
        if ($line.TrimStart().StartsWith("//") -or $line.Contains("i18n-ignore")) { continue }
        $code = $line
        $c = $code.IndexOf(" // ")
        if ($c -ge 0) { $code = $code.Substring(0, $c) }
        foreach ($m in [regex]::Matches($code, $literal)) {
            if ($m.Groups[1].Value -match '[가-힣]') { $problems += "${name}:${lineNo}: Korean string in editor code: `"$($m.Groups[1].Value)`"" }
        }
    }
}

# 2) Data text declared by the engine (translated by the editor with trData): field descriptions (last string), built-in scene kind names
foreach ($file in Get-ChildItem $engineDirs -File -Include *.cpp, *.h -Recurse) {
    if ((In-EditorDir $file.FullName) -or $file.FullName -match '[\\/](third_party|tests)[\\/]') { continue }
    $text = [IO.File]::ReadAllText($file.FullName, $utf8)
    foreach ($m in [regex]::Matches($text, '(?m)^\s*MEALKIT_(?:VIEW_)?FIELD(?:_FLAGS)?\(([^;]*)\);')) {
        $strings = [regex]::Matches($m.Groups[1].Value, $literal)
        if ($strings.Count -gt 0) {
            # "name|description|group=...|range=...": name, description and group are translated, the other attributes aren't text (FieldEditor.h)
            foreach ($part in (Unescape-C $strings[$strings.Count - 1].Groups[1].Value) -split '\|') {
                if ($part -match '^(range|step|unit|pick|gizmo|showIf)=|^required$') { continue }
                Add-Key ($part -replace '^group=', '') $file.Name
            }
        }
    }
    # The pattern above stops at a ; inside a text. Those texts count as used, but a missing translation isn't reported yet: some hold " = ", which the tables can't
    foreach ($m in [regex]::Matches($text, '(?m)^\s*MEALKIT_(?:VIEW_)?FIELD(?:_FLAGS)?\((?:' + $literal + '|[^;"])*\);')) {
        $strings = [regex]::Matches($m.Value, $literal)
        if ($strings.Count -gt 0) {
            # A text written as several literals in a row is one text
            $last = [regex]::Match($m.Value, '(?:' + $literal + '\s*)+\)\s*;$')
            $whole = if ($last.Success) { ([regex]::Matches($last.Value, $literal) | ForEach-Object { $_.Groups[1].Value }) -join "" } else { $strings[$strings.Count - 1].Groups[1].Value }
            foreach ($part in (Unescape-C $whole) -split '\|') { if ($part.Contains(";")) { $withSemicolon[$part] = $true } }
        }
    }
    foreach ($m in [regex]::Matches($text, 'makeBuiltin\(\w+,\s*' + $literal)) { Add-Key (Unescape-C $m.Groups[1].Value) $file.Name }
}
# The fields of a particle emitter ([Effects] page): name, description, group of each MKFX_FIELD / MKFX_CHOICE line (_IF, _AS: shown only with another field)
$fx = Join-Path $root "third_party/mkfx/src/Effect.cpp"
foreach ($m in [regex]::Matches([IO.File]::ReadAllText($fx, $utf8), '(?m)^\s+MKFX_(?:FIELD|CHOICE)(?:_IF|_AS)?\(.*$')) {
    foreach ($s in @([regex]::Matches($m.Value, $literal))[0..2]) { Add-Key (Unescape-C $s.Groups[1].Value) "mkfx Effect.cpp" }
}

# 3) Language tables
function Format-Specs([string]$s) { return ([regex]::Matches($s, '%[-+ #0]*\d*(?:\.\d+)?[hlzjt]*[diuxXfFeEgGcsp%]') | ForEach-Object { $_.Value }) -join " " }
foreach ($table in Get-ChildItem $stringsDir -Filter *.txt) {
    $entries = New-Object System.Collections.Hashtable ([StringComparer]::Ordinal) # tr("Copy") and tr("copy") are different keys
    $unused = 0
    $lineNo = 0
    foreach ($line in [IO.File]::ReadAllLines($table.FullName, $utf8)) {
        $lineNo++
        if ($line -eq "" -or $line.StartsWith("#")) { continue }
        $eq = $line.IndexOf(" = ")
        if ($eq -lt 0) { $problems += "$($table.Name):${lineNo}: missing ' = '"; continue }
        $key = Unescape-C $line.Substring(0, $eq)
        $value = Unescape-C $line.Substring($eq + 3)
        if ($entries.ContainsKey($key)) { $problems += "$($table.Name):${lineNo}: duplicate `"$key`"" }
        $entries[$key] = $value
        if (-not $keys.Contains($key) -and $withSemicolon.ContainsKey($key)) { continue }
        if (-not $keys.Contains($key)) { if ($table.Name -eq "ko.txt") { $problems += "$($table.Name):${lineNo}: unused `"$key`"" } else { $unused++ } }
        elseif ((Format-Specs $key) -ne (Format-Specs $value)) { $problems += "$($table.Name):${lineNo}: format differs from the original: `"$key`"" }
    }
    $missing = @($keys.Keys | Where-Object { -not $entries.ContainsKey($_) })
    if ($table.Name -eq "ko.txt") { foreach ($k in $missing) { $problems += "$($table.Name): missing `"$k`" ($($keys[$k]))" } }
    elseif (($missing.Count -or $unused) -and -not $List) { Write-Output "note $($table.Name): $($missing.Count) missing, $unused unused" }
    if ($List -and $table.Name -eq "ko.txt") {
        foreach ($k in $missing) { Write-Output (($k -replace '\\', '\\' -replace "`n", '\n') + " = ") }
    }
}

if ($List) { exit 0 }
if ($problems.Count -gt 0) {
    $problems | ForEach-Object { Write-Output $_ }
    Write-Output "FAIL editor strings: $($problems.Count) problem(s), $($keys.get_Count()) keys"
    exit 1
}
Write-Output "OK editor strings: $($keys.get_Count()) keys"
