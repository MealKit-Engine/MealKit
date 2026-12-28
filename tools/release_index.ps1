# Adds an engine package (tools\package_engine.ps1) to the suite release index MkManager reads (ROADMAP R2, docs/DECISIONS.md "How the Manager installs"):
#   tools\release_index.ps1 -Index <index.json> -Zip <mealkit-engine-*.zip> -Url <where the zip is downloaded from>
# The index is created if missing. Every engine patch stays listed (2026-12-15): a game pins an exact engine version, so adding 0.9.5 keeps 0.9.4. Adding a version that is already listed replaces its entry.
# Platforms: windows-x64 and linux-x64 packages share one index. Every engine and tool entry has a "platform" field; an entry without one (older indexes) is windows-x64.
# One tool keeps one entry per platform. The Manager package has one entry per platform too: "manager" is one entry (older indexes, one platform) or an array of them.
# Format (format 1):
# An editor language pack (mealkit-language-<code>-<version>.txt) sets that code's entry in "languages" (see below).
# A MkManager package (mkmanager-*.zip) sets the one "manager" entry instead; a tool package (mealkit-tool-<name>-*.zip,
# tools\package_tool.ps1, needs -Engines) sets that tool's entry in "tools": { "name", "version", "url", "size", "sha256", "protocol", "engines": ["0.9"], "summary", "icon" } (the last two from its manifest, when it has them).
#   { "format": 1, "manager": { "version": ..., "url": ..., "size": ..., "sha256": ... }, "engines": [ { "version": "0.9.4", "platform": "windows-x64", "url": "...", "size": 39366595, "sha256": "..." } ], "tools": [] }
# -Notes <address>: the release notes (Markdown) the Manager shows for the entry, in its "notes".
# Channels (docs/DECISIONS.md 2026-12-28 "Preview releases"): -Channel preview writes the entry into "preview": { "manager", "engines", "tools" } instead,
# which only a Manager from 0.13 reads, and only shows when its user asked for previews.
#   tools\release_index.ps1 -Index <index.json> -Promote 0.9.72     moves the preview entries of that release (their address has /v0.9.72/) to everyone's
# Signature: with the private key in the environment variable MEALKIT_INDEX_KEY every change signs the index again, and a signed index is not changed without it.
#   tools\release_index.ps1 -Index <index.json> -Sign               only signs (after an edit by hand)
#   tools\release_index.ps1 -NewKey <file>                          writes a new private key to the file and prints the public one for MkManager's
#                                                                   scripts/install.ps1 ($indexKeys). The file's text is the value of MEALKIT_INDEX_KEY
param(
    [string]$Index = "",
    [string]$Zip = "",
    [string]$Url = "",
    [Alias("Engines")][string]$ForEngines = "", # -Engines, tool packages only: engine MINORs it works with ("0.9" or "0.9,0.10")
    [string]$Notes = "",
    [ValidateSet("stable", "preview")][string]$Channel = "stable",
    [string]$Promote = "",
    [switch]$Sign,
    [string]$NewKey = ""
)
$ErrorActionPreference = "Stop"

# --- Signing (RSA 3072, SHA-256). The private key is one line: the eight numbers of the key in base64, separated by ":"
$keyParts = @("Modulus", "Exponent", "D", "P", "Q", "DP", "DQ", "InverseQ")
function New-Rsa { if ($PSVersionTable.PSVersion.Major -ge 6) { return [Security.Cryptography.RSA]::Create() } return New-Object Security.Cryptography.RSACng }
if ($NewKey) {
    if (Test-Path $NewKey) { Write-Host "[MealKit] $NewKey is there already: a key is never overwritten"; exit 1 }
    $rsa = New-Rsa
    $rsa.KeySize = 3072
    $numbers = $rsa.ExportParameters($true)
    [IO.File]::WriteAllText([IO.Path]::GetFullPath((Join-Path (Get-Location).Path $NewKey)), (($keyParts | ForEach-Object { [Convert]::ToBase64String($numbers.$_) }) -join ":"))
    Write-Host "[MealKit] Private key: $NewKey (the secret MEALKIT_INDEX_KEY; keep a copy somewhere safe, and out of git)"
    Write-Host "[MealKit] Public key, for `$indexKeys in MkManager's scripts/install.ps1:"
    Write-Output "$([Convert]::ToBase64String($numbers.Modulus)):$([Convert]::ToBase64String($numbers.Exponent))"
    exit 0
}
if (-not $Index) { Write-Host "[MealKit] -Index is needed"; exit 1 }
# Writes the index, signed when there is a key. The signature is a line of its own and covers every other byte of the file
function Write-Index([string]$json) {
    $json = $json.Replace("`r`n", "`n").TrimEnd() + "`n"
    if ($env:MEALKIT_INDEX_KEY) {
        $values = $env:MEALKIT_INDEX_KEY.Trim() -split ":"
        if ($values.Count -ne $keyParts.Count) { throw "MEALKIT_INDEX_KEY is not a key of release_index.ps1 -NewKey" }
        $numbers = New-Object Security.Cryptography.RSAParameters
        for ($i = 0; $i -lt $keyParts.Count; $i++) { $numbers.($keyParts[$i]) = [Convert]::FromBase64String($values[$i]) }
        $rsa = New-Rsa
        $rsa.ImportParameters($numbers)
        $signature = [Convert]::ToBase64String($rsa.SignData([Text.Encoding]::UTF8.GetBytes($json), [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1))
        $at = $json.IndexOf("`n") + 1 # after the opening brace
        $json = $json.Insert($at, "  `"signature`": `"$signature`",`n")
    } elseif ((Test-Path $Index) -and (Get-Content $Index -Raw -Encoding UTF8) -match '(?m)^  "signature": ') {
        Write-Host "[MealKit] $Index is signed and MEALKIT_INDEX_KEY is missing: Managers that check the signature would refuse it"; exit 1
    } else { Write-Host "[MealKit] Not signed (no MEALKIT_INDEX_KEY)" }
    [IO.File]::WriteAllText([IO.Path]::GetFullPath($Index), $json, (New-Object Text.UTF8Encoding $false))
}
if (-not $Promote -and -not $Sign) { # an entry to add
    if (-not $Url) { Write-Host "[MealKit] -Url is needed"; exit 1 }
    if (-not $Zip -or -not (Test-Path $Zip)) { Write-Host "[MealKit] $Zip not found"; exit 1 }
}
if ($Notes -and $Notes -notmatch '^https://') { Write-Host "[MealKit] -Notes is an https address"; exit 1 }
$name = if ($Zip) { Split-Path $Zip -Leaf } else { "" }
$platform = "windows-x64"
if ($name -match '-(windows-x64|linux-x64)\.zip$') { $platform = $Matches[1] }
$namePlain = $name -replace '-(windows-x64|linux-x64)\.zip$', '-windows-x64.zip' # the package patterns below are written once, for the Windows name
$engines = @()
$tools = @()
$managers = @()
$languages = @()
if (Test-Path $Index) {
    $old = Get-Content $Index -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($old.format -ne 1) { Write-Host "[MealKit] $Index has format $($old.format), this script writes 1"; exit 1 }
    if ($old.engines) { $engines = @($old.engines) }
    if ($old.tools) { $tools = @($old.tools) }
    if ($old.manager) { $managers = @($old.manager) }
    if ($old.languages) { $languages = @($old.languages) }
}
$preview = @{ manager = @(); engines = @(); tools = @() }
if ($old -and $old.preview) { foreach ($k in @($preview.Keys)) { if ($old.preview.$k) { $preview[$k] = @($old.preview.$k) } } }
$stable = @{ manager = $managers; engines = $engines; tools = $tools }
if ($Channel -eq "preview") { $managers = $preview.manager; $engines = $preview.engines; $tools = $preview.tools } # what the rest of the script changes
function Save {
    if ($Channel -eq "preview") {
        $preview.manager = @($managers); $preview.engines = @($engines); $preview.tools = @($tools)
        $managers = @($stable.manager); $engines = @($stable.engines); $tools = @($stable.tools)
    }
    # A preview that everyone's release caught up with is no preview any more
    $preview.manager = @($preview.manager | Where-Object { $p = $_; -not ($managers | Where-Object { (PlatformOf $_) -eq (PlatformOf $p) -and [version]$_.version -ge [version]$p.version }) })
    $preview.tools = @($preview.tools | Where-Object { $p = $_; -not ($tools | Where-Object { $_.name -eq $p.name -and (PlatformOf $_) -eq (PlatformOf $p) -and [version]$_.version -ge [version]$p.version }) })
    $preview.engines = @($preview.engines | Where-Object { $p = $_; -not ($engines | Where-Object { (PlatformOf $_) -eq (PlatformOf $p) -and $_.version -eq $p.version }) })
    $o = [ordered]@{ format = 1 }
    if ($managers.Count -eq 1) { $o.manager = $managers[0] } elseif ($managers.Count) { $o.manager = $managers } # one entry stays an object, like format 1 before Linux
    $o.engines = $engines
    $o.tools = $tools
    if ($languages.Count) { $o.languages = $languages } # only when there is one: an older Manager ignores the key either way
    if ($preview.manager.Count + $preview.engines.Count + $preview.tools.Count) {
        $o.preview = [ordered]@{ manager = @($preview.manager); engines = @($preview.engines); tools = @($preview.tools) }
    }
    Write-Index ([pscustomobject]$o | ConvertTo-Json -Depth 6)
}
function PlatformOf($e) { if ($e.platform) { return [string]$e.platform } return "windows-x64" }
function Entry([string]$v) {
    $e = [pscustomobject]@{ version = $v; platform = $platform; url = $Url; size = (Get-Item $Zip).Length; sha256 = (Get-FileHash $Zip -Algorithm SHA256).Hash.ToLower() }
    if ($Notes) { $e | Add-Member -NotePropertyName notes -NotePropertyValue $Notes }
    return $e
}
if ($Sign) {
    if (-not $env:MEALKIT_INDEX_KEY) { Write-Host "[MealKit] -Sign needs MEALKIT_INDEX_KEY"; exit 1 }
    Write-Index ((Get-Content $Index -Raw -Encoding UTF8) -replace '(?m)^  "signature": "[A-Za-z0-9+/=]+",\r?\n', '')
    Write-Host "[MealKit] $Index`: signed"
    exit 0
}
if ($Promote) {
    if ($Promote -notmatch '^\d+\.\d+\.\d+$') { Write-Host "[MealKit] -Promote takes an engine version, like 0.9.72"; exit 1 }
    $ofRelease = { param($e) ([string]$e.url).Contains("/v$Promote/") }
    $moved = 0
    foreach ($p in @($preview.manager | Where-Object { & $ofRelease $_ })) { $managers = @($managers | Where-Object { (PlatformOf $_) -ne (PlatformOf $p) }) + $p; $moved++ }
    foreach ($p in @($preview.tools | Where-Object { & $ofRelease $_ })) {
        $tools = @(@($tools | Where-Object { -not ($_.name -eq $p.name -and (PlatformOf $_) -eq (PlatformOf $p)) }) + $p | Sort-Object name, { PlatformOf $_ }); $moved++
    }
    foreach ($p in @($preview.engines | Where-Object { & $ofRelease $_ })) {
        $engines = @(@($engines | Where-Object { -not ($_.version -eq $p.version -and (PlatformOf $_) -eq (PlatformOf $p)) }) + $p |
            Sort-Object @{ Expression = { [version]$_.version }; Descending = $true }, { PlatformOf $_ }); $moved++
    }
    if (-not $moved) { Write-Host "[MealKit] $Index has no preview of release $Promote"; exit 1 }
    Save
    Write-Host "[MealKit] $Index`: $moved preview entries of $Promote are now everyone's"
    exit 0
}

# Editor language pack (mealkit-language-<code>-<version>.txt, the strings file itself, not a zip): one entry per language code, the newest, in "languages":
# { "code", "name", "version", "url", "size", "sha256" }. The name is the file's "#name = <name>" header line (engine/res/strings), platform independent
if ($name -match '^mealkit-language-([A-Za-z][A-Za-z0-9_-]*)-(\d+\.\d+\.\d+)\.txt$') {
    $code = $Matches[1]
    $v = $Matches[2]
    $head = Get-Content $Zip -Raw -Encoding UTF8
    if ($head -notmatch '(?m)^#name\s*=\s*(.+?)\s*$') { Write-Host "[MealKit] $name has no '#name = <name>' header line"; exit 1 }
    $display = $Matches[1]
    if ($head -notmatch '(?m)^#version\s*=\s*(\S+)\s*$' -or $Matches[1] -ne $v) { Write-Host "[MealKit] $name needs a '#version = $v' header line (the Manager compares it with the index)"; exit 1 }
    $existing = $languages | Where-Object { $_.code -eq $code } | Select-Object -First 1
    if ($existing -and [version]$existing.version -gt [version]$v) { Write-Host "[MealKit] $Index already has language $code $($existing.version), newer than $v"; exit 1 }
    $entry = [pscustomobject]@{ code = $code; name = $display; version = $v; url = $Url; size = (Get-Item $Zip).Length; sha256 = (Get-FileHash $Zip -Algorithm SHA256).Hash.ToLower() }
    $languages = @($languages | Where-Object { $_.code -ne $code }) + $entry
    $languages = @($languages | Sort-Object code)
    Save
    Write-Host "[MealKit] $Index`: language $code $v ($display)"
    exit 0
}

# MkManager package (its scripts\package.ps1): one entry per platform, the newest; the Manager's update check reads it
if ($namePlain -match '^(?:mkmanager|mealkit-manager)-(\d+\.\d+\.\d+)-windows-x64\.zip$') {
    $v = $Matches[1]
    $existing = $managers | Where-Object { (PlatformOf $_) -eq $platform } | Select-Object -First 1
    if ($existing -and [version]$existing.version -gt [version]$v) { Write-Host "[MealKit] $Index already has Manager $($existing.version) for $platform, newer than $v"; exit 1 }
    $managers = @($managers | Where-Object { (PlatformOf $_) -ne $platform }) + (Entry $v)
    Save
    Write-Host "[MealKit] $Index`: manager $v ($platform)"
    exit 0
}
# Tool package (tools\package_tool.ps1): one entry per tool, the newest, with its live protocol (from its mealkit-tool.txt) and
# the engine MINORs it works with (-Engines "0.9,0.10"): the Manager offers it only next to a matching engine
if ($namePlain -match '^mealkit-tool-([A-Za-z][A-Za-z0-9_-]*)-(\d+\.\d+\.\d+)-windows-x64\.zip$') {
    $toolName = $Matches[1]
    $v = $Matches[2]
    $minors = @($ForEngines -split '[,\s]+' | Where-Object { $_ })
    if (-not $minors.Count -or ($minors | Where-Object { $_ -notmatch '^\d+\.\d+$' })) { Write-Host "[MealKit] a tool needs -Engines with engine MINORs, like -Engines 0.9"; exit 1 }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path $Zip).Path)
    try {
        $item = $archive.GetEntry("mealkit-tool.txt")
        if (-not $item) { Write-Host "[MealKit] $name has no mealkit-tool.txt at its top"; exit 1 }
        $reader = New-Object IO.StreamReader($item.Open())
        $text = $reader.ReadToEnd()
        $reader.Close()
    } finally { $archive.Dispose() }
    if ($text -notmatch '(?m)^\s*protocol\s+(\d+)') { Write-Host "[MealKit] its mealkit-tool.txt has no protocol line"; exit 1 }
    $protocol = [int]$Matches[1]
    $existing = $tools | Where-Object { $_.name -eq $toolName -and (PlatformOf $_) -eq $platform } | Select-Object -First 1
    if ($existing -and [version]$existing.version -gt [version]$v) { Write-Host "[MealKit] $Index already has $toolName $($existing.version), newer than $v"; exit 1 }
    $entry = Entry $v
    $entry | Add-Member -NotePropertyName name -NotePropertyValue $toolName
    $entry | Add-Member -NotePropertyName protocol -NotePropertyValue $protocol
    $entry | Add-Member -NotePropertyName engines -NotePropertyValue $minors
    # Optional manifest lines the Manager shows on its Tools page
    foreach ($key in @("summary", "icon")) {
        if ($text -match "(?m)^\s*$key\s+(.+?)\s*$") { $entry | Add-Member -NotePropertyName $key -NotePropertyValue $Matches[1] }
    }
    $tools = @($tools | Where-Object { -not ($_.name -eq $toolName -and (PlatformOf $_) -eq $platform) }) + $entry
    $tools = @($tools | Sort-Object name, { PlatformOf $_ })
    Save
    Write-Host "[MealKit] $Index`: tool $toolName $v ($platform, protocol $protocol, engines $($minors -join ', '))"
    exit 0
}
if ($namePlain -notmatch '^mealkit-engine-(\d+)\.(\d+)\.(\d+)-windows-x64\.zip$') { Write-Host "[MealKit] not an engine, tool or Manager package name: $name"; exit 1 }
$version = "$($Matches[1]).$($Matches[2]).$($Matches[3])"
$minor = "$($Matches[1]).$($Matches[2])"
$engines = @($engines | Where-Object { -not ((PlatformOf $_) -eq $platform -and $_.version -eq $version) })
$engines += Entry $version
$engines = @($engines | Sort-Object @{ Expression = { [version]$_.version }; Descending = $true }, { PlatformOf $_ })
Save
Write-Host "[MealKit] $Index`: engine $version $platform ($($engines.Count) engine versions listed)"
exit 0
