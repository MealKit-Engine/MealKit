# Compares two desync dumps (docs/ROADMAP.md stage 3 "Desync diagnostic tools", format in engine/src/mealkit/game/DesyncDump.h).
#   powershell -File tools\desync_diff.ps1 -A build\desync\desync_..._p1.txt -B build\desync\desync_..._p2.txt [-Max 20]
#   powershell -File tools\desync_diff.ps1 -Folder build\desync      compares all files of the same match/tick with the first file (usually the host)
# Shows the first tick with differing hashes, state fields with differing values, and differing bodies (per attribute). Exit codes: 0 same, 1 different, 2 read failure.
param(
    [string]$A = "",
    [string]$B = "",
    [string]$Folder = "",
    [int]$Max = 20
)
$ErrorActionPreference = "Stop"

function Read-Dump([string]$path) {
    # Keys of an ordered table are kept as strings (looking up by integer finds by position, not by key)
    $d = @{ Path = $path; Head = [ordered]@{}; Hashes = [ordered]@{}; State = [ordered]@{}; Bodies = [ordered]@{} }
    $section = "head"
    $format = $false
    foreach ($line in [IO.File]::ReadAllLines($path)) {
        if ($line -eq "" -or $line.StartsWith("#")) { continue }
        if ($line.StartsWith("@format")) {
            if ($line.Trim() -notmatch '^@format desync (\d+)$') { throw "$path is not a desync dump ($line)" }
            if ([int]$Matches[1] -gt 1) { Write-Output "warning: $path is a newer format (version $($Matches[1]))" }
            $format = $true
            continue
        }
        if ($line -match '^\[(\w+)\]$') { $section = $Matches[1]; continue }
        switch ($section) {
            "head" { $i = $line.IndexOf(" "); if ($i -gt 0) { $d.Head[$line.Substring(0, $i)] = $line.Substring($i + 1) } }
            "hashes" { $p = $line.Split(" "); $d.Hashes[$p[0]] = $p[1] }
            "state" { $i = $line.IndexOf(" = "); if ($i -gt 0) { $d.State[$line.Substring(0, $i)] = $line.Substring($i + 3) } }
            # "body 3 <id> p ...", "character 3 p ...", "joint 3 <id> <id> ...": the kind belongs to the key, each kind counts from 0
            "bodies" {
                $p = $line.Split(" ", 3)
                $id = ""
                $rest = $p[2]
                if ($p[0] -eq "body") { $id, $rest = $p[2].Split(" ", 2) }
                $d.Bodies["$($p[0]) $($p[1])"] = @{ Id = $id; Rest = $rest }
            }
        }
    }
    if (-not $format) { throw "$path has no '@format desync' line" }
    return $d
}

# Body line "p x y z q x y z w v x y z w x y z" → values per attribute
function Split-Body([string]$rest) {
    $parts = [ordered]@{ "id" = @() } # the bodies a joint holds
    $name = "id"
    foreach ($t in $rest.Split(" ")) {
        if ($t -match '^[a-z]$') { $name = $t; $parts[$name] = @() } else { $parts[$name] += $t }
    }
    return $parts
}

function Compare-Dumps($a, $b) {
    $labelA = "player $($a.Head['player'])"
    $labelB = "player $($b.Head['player'])"
    Write-Output "== $(Split-Path -Leaf $a.Path)  vs  $(Split-Path -Leaf $b.Path)"
    $different = $false
    foreach ($key in @("seed", "content", "tick")) {
        if ($a.Head[$key] -ne $b.Head[$key]) {
            Write-Output "  $key differs: $($a.Head[$key]) vs $($b.Head[$key])$(if ($key -ne 'tick') { ' (not the same match or data)' })"
            $different = $true
        }
    }
    foreach ($d in @($a, $b)) { if ($d.Head.Contains("note")) { Write-Output "  note (player $($d.Head['player'])): $($d.Head['note'])" } }

    # First differing tick (among ticks present in both files)
    $first = $null
    foreach ($t in $a.Hashes.Keys) {
        if ($b.Hashes.Contains($t) -and $a.Hashes[$t] -ne $b.Hashes[$t]) { $first = $t; break }
    }
    if ($null -ne $first) {
        Write-Output "  first diverging tick: $first ($labelA $($a.Hashes[$first]), $labelB $($b.Hashes[$first]))"
        $different = $true
    } else {
        Write-Output "  tick hashes: no difference in the $(@($a.Hashes.Keys | Where-Object { $b.Hashes.Contains($_) }).Count) common tick(s)"
    }

    # State fields
    $fields = @()
    foreach ($k in $a.State.Keys) {
        if (-not $b.State.Contains($k)) { $fields += "  $k = $($a.State[$k])  (only in $labelA)" }
        elseif ($a.State[$k] -ne $b.State[$k]) { $fields += "  $k = $($a.State[$k])  vs  $($b.State[$k])" }
    }
    foreach ($k in $b.State.Keys) { if (-not $a.State.Contains($k)) { $fields += "  $k = $($b.State[$k])  (only in $labelB)" } }
    Write-Output "  state fields that differ at tick $($a.Head['tick']): $($fields.Count)"
    $fields | Select-Object -First $Max | ForEach-Object { Write-Output "  $_" }
    if ($fields.Count -gt $Max) { Write-Output "    ... $($fields.Count - $Max) more" }
    if ($fields.Count -gt 0) { $different = $true }

    # Bodies (matched by creation sequence number)
    $bodies = @()
    if ($a.Bodies.Count -ne $b.Bodies.Count) {
        $bodies += "  body count: $($a.Bodies.Count) vs $($b.Bodies.Count)"
    }
    foreach ($i in $a.Bodies.Keys) {
        if (-not $b.Bodies.Contains($i)) { continue }
        $x = $a.Bodies[$i]
        $y = $b.Bodies[$i]
        if ($x.Id -ne $y.Id) { $bodies += "  $i id $($x.Id) vs $($y.Id)"; continue }
        if ($x.Rest -eq $y.Rest) { continue }
        $px = Split-Body $x.Rest
        $py = Split-Body $y.Rest
        $what = @()
        foreach ($n in $px.Keys) {
            if (($px[$n] -join " ") -ne ($py[$n] -join " ")) { $what += "$n ($($px[$n] -join ' ') vs $($py[$n] -join ' '))" }
        }
        $bodies += "  $i$(if ($x.Id) { " [$($x.Id)]" }): $($what -join ', ')"
    }
    Write-Output "  bodies that differ at tick $($a.Head['tick']): $($bodies.Count) of $($a.Bodies.Count)"
    $bodies | Select-Object -First $Max | ForEach-Object { Write-Output "  $_" }
    if ($bodies.Count -gt $Max) { Write-Output "    ... $($bodies.Count - $Max) more" }
    if ($bodies.Count -gt 0) { $different = $true }
    if ($different) { $script:any = $true } # a function's Write-Output is output, so it's not used as a return value
}

# With 3+ dumps of the same match/tick: groups peers by hash at the first tick where they disagree; the minority group is the suspect (a bug on that machine, or a tampered client)
function Show-Verdict($dumps) {
    $first = $null
    foreach ($t in $dumps[0].Hashes.Keys) {
        $seen = @($dumps | Where-Object { $_.Hashes.Contains($t) } | ForEach-Object { $_.Hashes[$t] } | Select-Object -Unique)
        $count = @($dumps | Where-Object { $_.Hashes.Contains($t) }).Count
        if ($count -eq $dumps.Count -and $seen.Count -gt 1) { $first = $t; break }
    }
    if ($null -eq $first) { return }
    $groups = @($dumps | Group-Object { $_.Hashes[$first] } | Sort-Object Count -Descending)
    Write-Output "== verdict ($($dumps.Count) peers, first diverging tick $first)"
    foreach ($g in $groups) { Write-Output "  hash $($g.Name): player $(@($g.Group | ForEach-Object { $_.Head['player'] }) -join ', ')" }
    if ($groups.Count -gt 1 -and $groups[0].Count -gt $groups[1].Count) {
        $odd = @($groups | Select-Object -Skip 1 | ForEach-Object { $_.Group } | ForEach-Object { "player $($_.Head['player'])" })
        Write-Output "  odd one out (majority $($groups[0].Count) of $($dumps.Count)): $($odd -join ', ')"
        Write-Output "  -> compare the odd one against any majority dump to see the differing fields/bodies"
    } else {
        Write-Output "  no majority (split $(@($groups | ForEach-Object { $_.Count }) -join '/')): cannot tell which peer is wrong from hashes alone"
    }
}

try {
    $pairs = @()
    $verdictGroups = @()
    if ($Folder -ne "") {
        $files = @(Get-ChildItem $Folder -Filter "desync_*.txt" | Sort-Object Name)
        if ($files.Count -lt 2) { Write-Output "Need at least two dumps in $Folder"; exit 2 }
        # Groups by the same match (seed)/tick and compares the first file with the rest
        foreach ($group in ($files | Group-Object { $_.Name -replace '_p\d+\.txt$', '' })) {
            $g = @($group.Group)
            if ($g.Count -ge 3) { $verdictGroups += , $g }
            for ($i = 1; $i -lt $g.Count; $i++) { $pairs += , @($g[0].FullName, $g[$i].FullName) }
        }
        if ($pairs.Count -eq 0) { Write-Output "No two dumps of the same match and tick in $Folder"; exit 2 }
    } elseif ($A -ne "" -and $B -ne "") {
        $pairs += , @($A, $B)
    } else {
        Write-Output "Usage: desync_diff.ps1 -A <dump> -B <dump> | -Folder <folder> [-Max 20]"
        exit 2
    }
    $script:any = $false
    foreach ($p in $pairs) { Compare-Dumps (Read-Dump $p[0]) (Read-Dump $p[1]) }
    foreach ($g in $verdictGroups) { Show-Verdict @($g | ForEach-Object { Read-Dump $_.FullName }) }
    if ($script:any) { exit 1 }
    Write-Output "SAME"
    exit 0
} catch {
    Write-Output "ERROR: $($_.Exception.Message)"
    exit 2
}
