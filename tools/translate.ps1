# First drafts of a game's text in other languages, for a person to review (docs/CODING_MODEL.md "Game text and languages").
# It translates nothing and sends nothing anywhere: it lists what needs a translation, and checks and writes what a person or an AI agent
# hands back. MealKit-MCP's mealkit_translation_* tools run it.
#   tools\translate.ps1 status  -Project <game>                           per language: new, changed, draft and problem lines
#   tools\translate.ps1 todo    -Project <game> -Language ja [-Out f.json] the lines that want a draft, with the source text and its comment
#   tools\translate.ps1 write   -Project <game> -Language ja -From f.json  {"key": "text", ...}: checks each and writes it as a draft
#   tools\translate.ps1 approve -Project <game> -Language ja -Keys a.b,c.d | -All [-UseSuggestion]   marks lines as reviewed
#   tools\translate.ps1 track   -Project <game>                           records lines written by hand, so that later changes show
#   tools\translate.ps1 check   -Project <game>                           every translation line; exit 1 on a mistake
# The source language is the project's (mealkit.project "language"), or -Source. Only assets\strings\<code>.txt is game text.
# What is a draft and what was reviewed is in art\translations\<code>.txt, which the game doesn't ship. Rules:
#   - A line without a record there was written by hand: it counts as reviewed and is never overwritten.
#   - A draft that someone edits by hand counts as reviewed from then on.
#   - When the source of a reviewed line changes, the line stays; a new draft is kept as its suggestion until someone approves it.
param(
    [Parameter(Position = 0)][string]$Command = "status",
    [string]$Project = ".",
    [string]$Language = "",
    [string]$Languages = "",
    [string]$Source = "",
    [string]$From = "",
    [string]$Out = "",
    [string]$Keys = "",
    [switch]$All,
    [switch]$UseSuggestion,
    [switch]$DryRun,
    [switch]$Json
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = New-Object Text.UTF8Encoding($false)
$utf8 = New-Object Text.UTF8Encoding($false)
$knownLanguages = @("en", "ko", "ja", "zh-Hans", "zh-Hant", "es", "fr", "de", "pt-BR")

function Fail([string]$message) { Write-Host "[MealKit] $message"; exit 2 }

$root = (Resolve-Path -LiteralPath $Project).Path
$strings = Join-Path $root "assets/strings"
$records = Join-Path $root "art/translations"
if (-not $Source) {
    $Source = "en"
    $projectFile = Join-Path $root "mealkit.project"
    if (Test-Path -LiteralPath $projectFile) {
        foreach ($line in [IO.File]::ReadAllLines($projectFile, $utf8)) { if ($line -match '^language\s+(\S+)') { $Source = $Matches[1] } }
    }
}

# ---------------------------------------------------------------- Files

function New-Map { New-Object 'System.Collections.Generic.Dictionary[string,object]' ([StringComparer]::Ordinal) }

function Assert-Code([string]$code) {
    if ($code -cnotmatch '^[A-Za-z]{2,3}(-[A-Za-z0-9]{2,8})*$') { Fail "not a language code: $code" }
}

# The same reading as mealkit::loc::readStringsFile
function ConvertFrom-Escaped([string]$s) {
    return [regex]::Replace($s, '\\([n\\])', { param($m) if ($m.Groups[1].Value -ceq "n") { "`n" } else { "\" } })
}
function ConvertTo-Escaped([string]$s) { return $s.Replace("\", "\\").Replace("`r", "").Replace("`n", "\n") }

# Lines as they are, and per key: value, line index, the comment right above it
function Read-Strings([string]$path) {
    $file = @{ lines = (New-Object 'System.Collections.Generic.List[string]'); entries = (New-Map); order = (New-Object 'System.Collections.Generic.List[string]'); crlf = $false; exists = $false }
    if (-not (Test-Path -LiteralPath $path)) { return $file }
    $file.exists = $true
    $text = [IO.File]::ReadAllText($path, $utf8).TrimStart([char]0xFEFF)
    $file.crlf = $text.Contains("`r`n")
    if ($text.EndsWith("`n")) { $text = $text.Substring(0, $text.Length - 1) }
    $comment = @()
    foreach ($raw in $text.Split("`n")) {
        $line = $raw.TrimEnd("`r")
        $file.lines.Add($line)
        $t = $line.Trim()
        if ($t.StartsWith("#")) { $comment += $t.TrimStart("#").Trim(); continue }
        if ($t -match '^([A-Za-z][A-Za-z0-9._-]*)[ \t]*=(.*)$') {
            $key = $Matches[1]
            $value = ConvertFrom-Escaped $Matches[2].Trim(" `t".ToCharArray())
            if (-not $file.entries.ContainsKey($key)) {
                $file.entries[$key] = @{ value = $value; line = $file.lines.Count - 1; comment = ($comment -join " ") }
                $file.order.Add($key)
            }
        }
        $comment = @()
    }
    return $file
}

function Write-Lines([string]$path, $lines, [bool]$crlf) {
    $eol = "`n"
    if ($crlf) { $eol = "`r`n" }
    New-Item -ItemType Directory -Force (Split-Path -Parent $path) | Out-Null
    [IO.File]::WriteAllText($path, (($lines -join $eol) + $eol), $utf8)
}

$sha = [Security.Cryptography.SHA1]::Create()
function Get-Hash([string]$s) {
    return (($sha.ComputeHash($utf8.GetBytes($s)) | Select-Object -First 6 | ForEach-Object { $_.ToString("x2") }) -join "")
}

# key <tab> draft|reviewed <tab> source hash <tab> text hash [<tab> suggestion's source hash <tab> suggestion]
function Read-Records([string]$code) {
    $map = New-Map
    $path = Join-Path $records "$code.txt"
    if (Test-Path -LiteralPath $path) {
        foreach ($line in [IO.File]::ReadAllLines($path, $utf8)) {
            $p = $line.Split("`t")
            if ($p.Count -lt 4) { continue }
            $r = @{ state = $p[1]; source = $p[2]; text = $p[3]; suggestionSource = ""; suggestion = "" }
            if ($p.Count -ge 6) { $r.suggestionSource = $p[4]; $r.suggestion = ConvertFrom-Escaped $p[5] }
            $map[$p[0]] = $r
        }
    }
    return , $map
}

function Write-Records([string]$code, $map) {
    $names = [string[]]@($map.Keys)
    [Array]::Sort($names, [StringComparer]::Ordinal)
    $lines = @("# Which translated lines are drafts and which were reviewed (tools/translate.ps1). Keep it in version control.", "@format translation-review 1")
    foreach ($k in $names) {
        $r = $map[$k]
        $line = "$k`t$($r.state)`t$($r.source)`t$($r.text)"
        if ($r.suggestion) { $line += "`t$($r.suggestionSource)`t$((ConvertTo-Escaped $r.suggestion).Replace("`t", " "))" }
        $lines += $line
    }
    Write-Lines (Join-Path $records "$code.txt") $lines $false
}

# ---------------------------------------------------------------- State of a line

# new: no line. draft / reviewed: up to date. changed: a draft of an older source. outdated: reviewed, and the source changed since.
function Get-State([string]$key, $src, $dst, $map) {
    if (-not $dst.entries.ContainsKey($key)) { return "new" }
    if (-not $map.ContainsKey($key)) { return "untracked" }
    $r = $map[$key]
    if ((Get-Hash $dst.entries[$key].value) -cne $r.text) { return "edited" }
    $same = (Get-Hash $src.entries[$key].value) -ceq $r.source
    if ($r.state -ceq "draft") { if ($same) { return "draft" } else { return "changed" } }
    if ($same) { return "reviewed" } else { return "outdated" }
}

# Brings the records up to what is in the files: hand-written and hand-edited lines become reviewed, lines that are gone are dropped
function Sync-Records($src, $dst, $map) {
    foreach ($k in @($map.Keys)) { if (-not ($src.entries.ContainsKey($k) -and $dst.entries.ContainsKey($k))) { [void]$map.Remove($k) } }
    foreach ($k in $src.order) {
        $state = Get-State $k $src $dst $map
        if ($state -eq "untracked" -or $state -eq "edited") {
            $map[$k] = @{ state = "reviewed"; source = (Get-Hash $src.entries[$k].value); text = (Get-Hash $dst.entries[$k].value); suggestionSource = ""; suggestion = "" }
        }
    }
}

# ---------------------------------------------------------------- Checks

# Characters the fonts in assets/fonts have (what mealkit_stringcheck looks at when the game is built): per font, the first and last
# character of its ranges, sorted as the font file keeps them. $null: no fonts, nothing to check
function Get-FontCharacters {
    $files = @(Get-ChildItem -LiteralPath (Join-Path $root "assets/fonts") -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { @(".ttf", ".otf", ".ttc") -contains $_.Extension.ToLowerInvariant() })
    $fonts = @()
    foreach ($file in $files) {
        try {
            $b = [IO.File]::ReadAllBytes($file.FullName)
            $u16 = { param($o) ([int]$b[$o] -shl 8) -bor [int]$b[$o + 1] }
            $u32 = { param($o) ((& $u16 $o) * 65536) + (& $u16 ($o + 2)) }
            $base = 0
            if ([Text.Encoding]::ASCII.GetString($b, 0, 4) -ceq "ttcf") { $base = & $u32 12 }
            $cmap = 0
            $tables = & $u16 ($base + 4)
            for ($i = 0; $i -lt $tables; $i++) {
                $o = $base + 12 + 16 * $i
                if ([Text.Encoding]::ASCII.GetString($b, $o, 4) -ceq "cmap") { $cmap = & $u32 ($o + 8) }
            }
            if (-not $cmap) { continue }
            $four = 0; $twelve = 0
            $count = & $u16 ($cmap + 2)
            for ($i = 0; $i -lt $count; $i++) {
                $sub = $cmap + (& $u32 ($cmap + 4 + 8 * $i + 4))
                $format = & $u16 $sub
                if ($format -eq 12) { $twelve = $sub } elseif ($format -eq 4) { $four = $sub }
            }
            $starts = New-Object 'System.Collections.Generic.List[int]'
            $ends = New-Object 'System.Collections.Generic.List[int]'
            if ($twelve) {
                $groups = & $u32 ($twelve + 12)
                for ($i = 0; $i -lt $groups; $i++) {
                    $o = $twelve + 16 + 12 * $i
                    $starts.Add((& $u32 $o))
                    $ends.Add((& $u32 ($o + 4)))
                }
            } elseif ($four) {
                $segments = (& $u16 ($four + 6)) / 2
                for ($i = 0; $i -lt $segments; $i++) {
                    $end = & $u16 ($four + 14 + 2 * $i)
                    $start = & $u16 ($four + 16 + 2 * $segments + 2 * $i)
                    if ($start -ne 0xFFFF) { $starts.Add($start); $ends.Add($end) }
                }
            }
            if ($starts.Count) { $fonts += @{ starts = $starts.ToArray(); ends = $ends.ToArray() } }
        } catch { Write-Host "[MealKit] cannot read the font $($file.Name)" }
    }
    if ($fonts.Count -eq 0) { return $null }
    return , $fonts
}

function Get-MissingCharacters([string]$text, $fonts) {
    $missing = @()
    if ($null -eq $fonts) { return $missing }
    for ($i = 0; $i -lt $text.Length; $i++) {
        $cp = [int]$text[$i]
        if ([char]::IsHighSurrogate($text[$i]) -and $i + 1 -lt $text.Length) { $cp = [char]::ConvertToUtf32($text, $i); $i++ }
        if ($cp -lt 0x20) { continue }
        $found = $false
        foreach ($font in $fonts) {
            $at = [Array]::BinarySearch($font.starts, $cp)
            if ($at -lt 0) { $at = (-bnot $at) - 1 }
            if ($at -ge 0 -and $cp -le $font.ends[$at]) { $found = $true; break }
        }
        if (-not $found) { $missing += "U+{0:X4}" -f $cp }
    }
    return @($missing | Select-Object -Unique)
}

function Get-Marks([string]$text, [string]$pattern) {
    $found = [string[]]@([regex]::Matches($text, $pattern) | ForEach-Object Value)
    [Array]::Sort($found, [StringComparer]::Ordinal)
    return $found -join " "
}

# East Asian characters are about twice as wide as Latin ones
function Get-Width([string]$text) {
    $w = 0
    foreach ($c in $text.ToCharArray()) { if ([int]$c -ge 0x1100) { $w += 2 } else { $w += 1 } }
    return $w
}

# Mistakes keep a line from being written; warnings are for the person who reviews it
function Test-Line([string]$source, [string]$text, $fonts) {
    $errors = @(); $warnings = @()
    if ($source -and -not $text.Trim()) { $errors += "the translation is empty" }
    foreach ($kind in @(@{ name = "placeholders"; pattern = '\{[A-Za-z0-9_.-]*\}' }, @{ name = "tags"; pattern = '</?[A-Za-z0-9]+>' })) {
        $want = Get-Marks $source $kind.pattern
        $have = Get-Marks $text $kind.pattern
        if ($want -cne $have) { $errors += "$($kind.name) differ: the source has '$want', the translation '$have'" }
    }
    $missing = @(Get-MissingCharacters $text $fonts)
    if ($missing.Count) { $errors += "not in any font of assets/fonts (the build would fail; add a font for this language): $(($missing | Select-Object -First 8) -join ' ')" }
    if (($source.Split("`n")).Count -ne ($text.Split("`n")).Count) { $warnings += "another number of lines than the source" }
    $a = Get-Width $source
    $b = Get-Width $text
    if ($b -gt $a * 1.6 + 6) { $warnings += "much longer than the source ($b against $a wide); check that it fits" }
    return @{ errors = $errors; warnings = $warnings }
}

# ---------------------------------------------------------------- Commands

$sourcePath = Join-Path $strings "$Source.txt"
Assert-Code $Source
$src = Read-Strings $sourcePath
if (-not $src.exists) { Fail "no source text: $sourcePath (give -Source <code>)" }

function Get-Targets {
    if ($Language) { $list = @($Language) }
    elseif ($Languages -eq "all") { $list = $knownLanguages }
    elseif ($Languages) { $list = @($Languages.Split(",") | ForEach-Object { $_.Trim() } | Where-Object { $_ }) }
    else {
        $list = @(Get-ChildItem -LiteralPath $strings -Filter *.txt | Where-Object { -not $_.BaseName.Contains(".") } | ForEach-Object BaseName | Sort-Object)
    }
    foreach ($code in $list) { Assert-Code $code }
    return @($list | Where-Object { $_ -cne $Source })
}

function Get-One {
    if (-not $Language) { Fail "give -Language <code>" }
    Assert-Code $Language
    if ($Language -ceq $Source) { Fail "$Language is the source language" }
    return $Language
}

function Write-Result($value) { Write-Output (ConvertTo-Json -InputObject $value -Depth 6) }

switch ($Command) {
    { $_ -eq "status" -or $_ -eq "check" } {
        $fonts = Get-FontCharacters
        $report = @()
        $mistakes = 0
        foreach ($code in Get-Targets) {
            $dst = Read-Strings (Join-Path $strings "$code.txt")
            $map = Read-Records $code
            $count = @{ new = 0; changed = 0; outdated = 0; draft = 0; reviewed = 0; untracked = 0; edited = 0 }
            $problems = @()
            foreach ($k in $src.order) {
                $state = Get-State $k $src $dst $map
                $count[$state]++
                if ($state -eq "new") { continue }
                $t = Test-Line $src.entries[$k].value $dst.entries[$k].value $fonts
                foreach ($e in $t.errors) { $problems += @{ key = $k; kind = "error"; message = $e }; $mistakes++ }
                foreach ($w in $t.warnings) { $problems += @{ key = $k; kind = "warning"; message = $w } }
            }
            $unused = @($dst.order | Where-Object { -not $src.entries.ContainsKey($_) })
            $suggestions = @($map.Keys | Where-Object { $map[$_].suggestion }).Count
            $report += @{ language = $code; new = $count.new; changed = $count.changed; outdated = $count.outdated; draft = $count.draft
                reviewed = $count.reviewed + $count.untracked + $count.edited; untracked = $count.untracked; suggestions = $suggestions
                unused = $unused.Count; problems = @($problems) }
        }
        if ($Json) { Write-Result @{ source = $Source; lines = $src.order.Count; languages = @($report) } }
        else {
            Write-Output "source: $Source, $($src.order.Count) lines"
            foreach ($r in $report) {
                Write-Output ("{0}: {1} new, {2} changed, {3} drafts to review, {4} reviewed, {5} reviewed but the source changed, {6} unused" -f
                    $r.language, $r.new, $r.changed, $r.draft, $r.reviewed, $r.outdated, $r.unused)
                foreach ($p in $r.problems) { Write-Output "  $($p.kind): $($p.key): $($p.message)" }
                if ($r.untracked) { Write-Output "  $($r.untracked) hand-written line(s) not tracked yet: run 'track' so that later changes of their source show" }
            }
        }
        if ($Command -eq "check" -and $mistakes) { exit 1 }
    }
    "todo" {
        $code = Get-One
        $dst = Read-Strings (Join-Path $strings "$code.txt")
        $map = Read-Records $code
        $items = @()
        foreach ($k in $src.order) {
            $state = Get-State $k $src $dst $map
            if (@("new", "changed", "outdated") -notcontains $state) { continue }
            if ($state -eq "outdated" -and $map[$k].suggestionSource -ceq (Get-Hash $src.entries[$k].value)) { continue } # has its suggestion
            $item = [ordered]@{ key = $k; state = $state; source = $src.entries[$k].value }
            if ($dst.entries.ContainsKey($k)) { $item.current = $dst.entries[$k].value }
            if ($src.entries[$k].comment) { $item.comment = $src.entries[$k].comment }
            $items += $item
        }
        $result = [ordered]@{ source = $Source; language = $code; items = @($items) }
        if ($Out) {
            [IO.File]::WriteAllText($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out), (ConvertTo-Json -InputObject $result -Depth 6), $utf8)
            Write-Output "$($items.Count) line(s) for $code in $Out"
        } else { Write-Result $result }
    }
    "write" {
        $code = Get-One
        if (-not $From) { Fail "give -From <file.json>" }
        $given = [IO.File]::ReadAllText((Resolve-Path -LiteralPath $From).Path, $utf8) | ConvertFrom-Json
        $fonts = Get-FontCharacters
        $path = Join-Path $strings "$code.txt"
        $dst = Read-Strings $path
        $map = Read-Records $code
        Sync-Records $src $dst $map
        $written = @(); $suggested = @(); $refused = @(); $warnings = @()
        $added = New-Map
        foreach ($p in $given.PSObject.Properties) {
            $k = $p.Name
            if (-not $src.entries.ContainsKey($k)) { $refused += @{ key = $k; message = "no such key in $Source.txt" }; continue }
            if ($p.Value -isnot [string]) { $refused += @{ key = $k; message = "the text must be a string" }; continue }
            $text = $p.Value.Replace("`r", "").Trim(" `t".ToCharArray())
            $t = Test-Line $src.entries[$k].value $text $fonts
            if ($t.errors.Count) { $refused += @{ key = $k; message = ($t.errors -join "; ") }; continue }
            $state = Get-State $k $src $dst $map
            $sourceHash = Get-Hash $src.entries[$k].value
            if ($state -eq "reviewed") { $refused += @{ key = $k; message = "already reviewed, and its source is the same" }; continue }
            foreach ($w in $t.warnings) { $warnings += @{ key = $k; message = $w } }
            if ($state -eq "outdated") {
                $map[$k].suggestion = $text
                $map[$k].suggestionSource = $sourceHash
                $suggested += $k
                continue
            }
            if ($state -eq "new") { $added[$k] = $text }
            else { $dst.lines[$dst.entries[$k].line] = "$k = $(ConvertTo-Escaped $text)" }
            $map[$k] = @{ state = "draft"; source = $sourceHash; text = (Get-Hash $text); suggestionSource = ""; suggestion = "" }
            $written += $k
        }
        if (-not $DryRun) {
            if ($added.Count) {
                if (-not $dst.exists) {
                    # A new file has the source's layout: its sections and comments, and the lines there are
                    $dst.crlf = $src.crlf
                    $dst.lines.Add("# $code game text. Drafts until reviewed: art/translations/$code.txt. Format: see $Source.txt beside it.")
                    $byLine = @{}
                    foreach ($k in $src.order) { $byLine[$src.entries[$k].line] = $k }
                    for ($i = 0; $i -lt $src.lines.Count; $i++) {
                        $t = $src.lines[$i].Trim()
                        if ($byLine.ContainsKey($i)) {
                            $k = $byLine[$i]
                            if ($added.ContainsKey($k)) { $dst.lines.Add("$k = $(ConvertTo-Escaped $added[$k])") }
                        } elseif ((-not $t -and $dst.lines[$dst.lines.Count - 1]) -or $t.StartsWith("@")) { $dst.lines.Add($src.lines[$i]) }
                    }
                } else {
                    # Each new line goes after the line of the key before it in the source
                    # (one before every key there goes in front of the first of them)
                    $after = @{}
                    $last = $dst.lines.Count - 1
                    if ($dst.order.Count) { $last = $dst.entries[$dst.order[0]].line - 1 }
                    foreach ($k in $src.order) {
                        if ($dst.entries.ContainsKey($k)) { $last = $dst.entries[$k].line }
                        elseif ($added.ContainsKey($k)) {
                            if (-not $after.ContainsKey($last)) { $after[$last] = @() }
                            $after[$last] += "$k = $(ConvertTo-Escaped $added[$k])"
                        }
                    }
                    foreach ($at in @($after.Keys | Sort-Object -Descending)) { $dst.lines.InsertRange($at + 1, [string[]]$after[$at]) }
                }
            }
            if ($written.Count) { Write-Lines $path $dst.lines $dst.crlf }
            if ($written.Count -or $suggested.Count -or $map.Count) { Write-Records $code $map }
        }
        if ($Json) { Write-Result @{ language = $code; dryRun = [bool]$DryRun; written = @($written); suggested = @($suggested); refused = @($refused); warnings = @($warnings) } }
        else {
            $verb = "written as drafts"
            if ($DryRun) { $verb = "would be written" }
            Write-Output "${code}: $($written.Count) $verb, $($suggested.Count) kept as suggestions beside reviewed lines, $($refused.Count) refused"
            foreach ($r in $refused) { Write-Output "  refused: $($r.key): $($r.message)" }
            foreach ($w in $warnings) { Write-Output "  warning: $($w.key): $($w.message)" }
        }
        if ($refused.Count) { exit 1 }
    }
    "approve" {
        $code = Get-One
        $wanted = @($Keys.Split(",") | ForEach-Object { $_.Trim() } | Where-Object { $_ })
        if (-not $All -and -not $wanted.Count) { Fail "give -Keys a,b or -All" }
        $path = Join-Path $strings "$code.txt"
        $dst = Read-Strings $path
        if (-not $dst.exists) { Fail "no $path" }
        $map = Read-Records $code
        Sync-Records $src $dst $map
        if ($All) { $wanted = @($src.order | Where-Object { $map.ContainsKey($_) }) }
        $approved = 0; $replaced = 0; $left = @()
        foreach ($k in $wanted) {
            if (-not $map.ContainsKey($k)) { Write-Output "  ${k}: no translation to approve"; continue }
            $r = $map[$k]
            $sourceHash = Get-Hash $src.entries[$k].value
            if ($UseSuggestion -and $r.suggestion -and $r.suggestionSource -ceq $sourceHash) {
                $dst.lines[$dst.entries[$k].line] = "$k = $(ConvertTo-Escaped $r.suggestion)"
                $r.text = Get-Hash $r.suggestion
                $replaced++
            } elseif ($All -and $r.source -cne $sourceHash) {
                $left += $k # -All approves what is up to date; a line whose source changed is approved by name
                continue
            }
            if ($r.state -cne "reviewed" -or $r.source -cne $sourceHash) { $approved++ }
            $r.state = "reviewed"; $r.source = $sourceHash; $r.suggestion = ""; $r.suggestionSource = ""
        }
        if (-not $DryRun) {
            if ($replaced) { Write-Lines $path $dst.lines $dst.crlf }
            Write-Records $code $map
        }
        Write-Output "${code}: $approved line(s) marked reviewed, $replaced replaced by their suggestion"
        if ($left.Count) { Write-Output "  not approved, the source changed since (name them with -Keys to keep them as they are): $($left -join ', ')" }
    }
    "track" {
        foreach ($code in Get-Targets) {
            $dst = Read-Strings (Join-Path $strings "$code.txt")
            if (-not $dst.exists) { continue }
            $map = Read-Records $code
            $before = $map.Count
            Sync-Records $src $dst $map
            if (-not $DryRun) { Write-Records $code $map }
            Write-Output "${code}: $($map.Count) line(s) tracked ($before before)"
        }
    }
    default { Fail "unknown command '$Command' (status, todo, write, approve, track, check)" }
}
exit 0
