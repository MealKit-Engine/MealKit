# Repo and lock helpers shared by tools\module_engine.ps1 (modules.lock) and tools\sample.ps1 (samples.lock). Dot-sourced:
#   . "$PSScriptRoot\lock_repo.ps1"
# Lock lines are "<kind> <name> <repo url> <tag> <commit> [<path in the repo>]"; a missing path means the repo root.
$utf8NoBom = New-Object System.Text.UTF8Encoding $false

function Read-LockFile([string]$path, [string]$kind, [int]$fields) {
    $entries = @()
    foreach ($line in [IO.File]::ReadAllLines($path)) {
        $t = $line.Trim()
        if (-not $t -or $t.StartsWith("#") -or $t.StartsWith("@format")) { continue }
        $p = $t -split '\s+'
        if ($p[0] -ne $kind -or $p.Count -lt $fields) { throw "$(Split-Path -Leaf $path): bad line '$t'" }
        $entries += [pscustomobject]@{ Name = $p[1]; Url = $p[2]; Tag = $p[3]; Commit = $p[4]; Path = $(if ($p.Count -gt 5) { $p[5] } else { "." }) }
    }
    return $entries
}

function Write-LockFile([string]$path, [string[]]$header, [string]$kind, $entries, [bool]$withPath) {
    $lines = @($header)
    foreach ($e in $entries) {
        $line = "$kind $($e.Name) $($e.Url) $($e.Tag) $($e.Commit)"
        if ($withPath) { $line += " $($e.Path)" }
        $lines += $line
    }
    [IO.File]::WriteAllText($path, (($lines -join "`r`n") + "`r`n"), $utf8NoBom)
}

. "$PSScriptRoot/workspace_repo.ps1"

function Repo-Name($url) { return ($url.TrimEnd("/") -split "/")[-1] }

# The repo checkout for an entry: the checkout in the workspace (workspace_repo.ps1), or a clone in the per-user cache ($cacheFolder under MealKit)
function Get-RepoDir($e, [string]$workspace, [string]$cacheFolder) {
    $checkout = Get-WorkspaceRepo $workspace (Repo-Name $e.Url)
    if (Test-Path (Join-Path $checkout ".git")) { return $checkout }
    $cacheRoot = if ($env:LOCALAPPDATA) { $env:LOCALAPPDATA } elseif ($env:XDG_CACHE_HOME) { $env:XDG_CACHE_HOME } else { Join-Path $HOME ".cache" }
    $cache = Join-Path $cacheRoot ("MealKit\$cacheFolder\" + (Repo-Name $e.Url))
    if (-not (Test-Path (Join-Path $cache ".git"))) {
        & git clone --quiet $e.Url $cache
        if ($LASTEXITCODE -ne 0) { throw "could not clone $($e.Url)" }
    }
    & git -C $cache fetch --quiet --tags
    return $cache
}

function Git-Lines($dir, [string[]]$arguments) {
    $out = & git -C $dir @arguments
    if ($LASTEXITCODE -ne 0) { throw "git $($arguments -join ' ') failed in $dir" }
    return @($out)
}

# Files at the locked commit below the entry's path: relative path -> blob id. $skip decides which relative paths stay out.
function Get-LockedFiles($e, $dir, [scriptblock]$skip) {
    $files = @{}
    $prefix = if ($e.Path -eq ".") { "" } else { $e.Path.TrimEnd("/") + "/" }
    $spec = if ($prefix) { @($e.Commit, "--", $prefix) } else { @($e.Commit) }
    foreach ($line in Git-Lines $dir (@("ls-tree", "-r") + $spec)) {
        $tab = $line.IndexOf("`t")
        $blob = ($line.Substring(0, $tab) -split ' ')[2]
        $rel = $line.Substring($tab + 1).Substring($prefix.Length)
        if (& $skip $rel) { continue }
        $files[$rel] = $blob
    }
    return $files
}

# Is the file what this blob holds, line endings aside? Computed here: a git process per file took a minute for the samples on Windows
function Test-GitBlob([string]$file, [string]$blob) { return Test-GitBlobBytes ([IO.File]::ReadAllBytes($file)) $blob }
function Test-GitBlobBytes([byte[]]$bytes, [string]$blob) {
    if ((Get-BlobId $bytes) -eq $blob) { return $true }
    $latin1 = [Text.Encoding]::GetEncoding(28591) # one character per byte
    $text = $latin1.GetString($bytes)
    if (-not $text.Contains("`r`n") -or $text.Contains("`0")) { return $false } # git leaves binary files alone
    return (Get-BlobId $latin1.GetBytes($text.Replace("`r`n", "`n"))) -eq $blob
}
function Get-BlobId([byte[]]$bytes) {
    $head = [Text.Encoding]::ASCII.GetBytes("blob $($bytes.Length)`0")
    $sha = [Security.Cryptography.SHA1]::Create()
    try {
        [void]$sha.TransformBlock($head, 0, $head.Length, $null, 0)
        [void]$sha.TransformFinalBlock($bytes, 0, $bytes.Length)
        return [BitConverter]::ToString($sha.Hash).Replace("-", "").ToLowerInvariant()
    } finally { $sha.Dispose() }
}

# Writes blobs' bytes to files: $files is full path -> blob id. One git process for all of them (one per file took a minute for a sample)
function Copy-GitBlobs($dir, [hashtable]$files) {
    if (-not $files.Count) { return }
    # git's bytes as they are: PowerShell 7 rewrites redirected output line by line and drops empty lines
    $psi = New-Object Diagnostics.ProcessStartInfo "git", "-C `"$dir`" cat-file --batch"
    $psi.UseShellExecute = $false
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $proc = [Diagnostics.Process]::Start($psi)
    $in = $proc.StandardInput.BaseStream
    $out = New-Object IO.BufferedStream $proc.StandardOutput.BaseStream, 65536
    $buffer = New-Object byte[] 65536
    $ask = {
        param($id)
        $bytes = [Text.Encoding]::ASCII.GetBytes("$id`n")
        $in.Write($bytes, 0, $bytes.Length)
        $in.Flush()
        $line = New-Object Text.StringBuilder
        while (($c = $out.ReadByte()) -ge 0 -and $c -ne 10) { [void]$line.Append([char]$c) }
        return $line.ToString()
    }
    try {
        [void](& $ask "") # Windows PowerShell may have sent a byte order mark first: this line takes it, git answers "missing"
        foreach ($full in $files.Keys) {
            $answer = & $ask $files[$full] # "<id> blob <size>", the bytes, a line feed
            if ($answer -notmatch ' blob (\d+)$') { throw "could not read blob $($files[$full]) from $dir ($answer)" }
            $left = [long]$Matches[1]
            $stream = [IO.File]::Create($full)
            try {
                while ($left -gt 0) {
                    $got = $out.Read($buffer, 0, [int][Math]::Min($left, $buffer.Length))
                    if ($got -le 0) { throw "git stopped while reading blob $($files[$full]) from $dir" }
                    $stream.Write($buffer, 0, $got)
                    $left -= $got
                }
            } finally { $stream.Close() }
            [void]$out.ReadByte()
        }
    } finally {
        $in.Close()
        $proc.WaitForExit()
    }
}

function Remove-EmptyDirectories([string]$root) {
    Get-ChildItem -Path $root -Recurse -Directory | Sort-Object { $_.FullName.Length } -Descending |
        Where-Object { -not (Get-ChildItem -LiteralPath $_.FullName -Force) } | Remove-Item -Force
}

function Is-Junction($path) {
    if (-not (Test-Path $path)) { return $false }
    return [bool]((Get-Item $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)
}

# Linux/macOS have no junctions (New-Item makes nothing there): a symbolic link, which Is-Junction sees as a reparse point too
function New-DirectoryLink([string]$path, [string]$target) {
    $linkType = if ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT) { "Junction" } else { "SymbolicLink" }
    New-Item -ItemType $linkType -Path $path -Target $target | Out-Null
    if (-not (Is-Junction $path)) { throw "could not link $path to $target" }
}

# After a link replaces the synced copy: the checkout's files get the current time. Ninja compares times only, and a checkout file older than the
# objects built from the copy would count as already built (stale code in the exe). Contents don't change, so git sees no difference.
function Update-SourceTimes([string]$dir) {
    $now = Get-Date
    foreach ($rel in Git-Lines $dir @("-c", "core.quotepath=off", "ls-files", "--cached", "--others", "--exclude-standard")) {
        $full = Join-Path $dir $rel
        if ([IO.File]::Exists($full)) { [IO.File]::SetLastWriteTime($full, $now) }
    }
}

function Newest-Tag($dir) { return (& git -C $dir tag --list "v*" --sort=-v:refname | Select-Object -First 1) }
