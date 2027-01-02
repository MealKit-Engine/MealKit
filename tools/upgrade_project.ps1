# Upgrades a game project to the current engine's templates.
#   powershell -ExecutionPolicy Bypass -File tools\upgrade_project.ps1 -Project <project folder> [-DryRun] [-Force] [-Source] [-KeepModules]
#
# - Handles only files managed by the template (build.bat, editor.bat, CMakeLists.txt, CLAUDE.md, README.md, .clang-format, etc.; .vscode and .clangd are written by ide.ps1, not the template).
#   source/ and assets/ aren't touched (except with -Source).
# - Files the user didn't edit (matching the hash in .mealkit-template) are replaced with the new template. Edited files aren't overwritten;
#   the new content is left as <file>.new to show the difference. -Force replaces edited files too.
# - mealkit.project only gets its engine and engineVersion lines changed (name/start scene/game items unchanged, line format unchanged too).
#   Engine 0.9.1 lines enginePreset/engineModules/engineWithout/engineModuleVersion are dropped and become engine module copies in modules/.
# - A project from before 0.9.2 with no engine modules in modules/ gets the standard ones copied in (tools\module.ps1 add -Preset standard), like a new
#   project. From 0.9.2 on, none in modules/ means only the kernel, so it is left alone.
# - Files from before the change are kept in .upgrade_backup\<time>\.
# - -Source: replaces source/ game code with the code of the template the project was made from (mealkit.project "templateName": arena = samples/sandbox (fetched by tools\sample.ps1), sample = the repo recorded in .mealkit-template,
#   empty = templates/empty). Files you edited or added stay, like the template files above (<file>.new next to an edited one); template files that left the
#   sample are deleted (backed up). A project from before 0.9.89 has no record of its game code, so every file that differs counts as edited.
#   -Force takes the sample's code everywhere and deletes your own source/sim, view and app files too (backed up). Only missing files are added to assets/ (no overwriting).
# - Engine modules in modules/ older than this engine's are updated to its copies (tools\module.ps1 update): an older copy doesn't build against the
#   newer kernel and libraries. Files you edited in them are kept (<file>.new beside them) and the folder is backed up first. Not updated: a module added
#   from a folder or git address of your own, one an engine 0.9.1 line pins to a version, and all of them with -KeepModules.
#   Source modules (gameplay code) aren't updated here (tools\module.ps1 update -All).
param(
    [Parameter(Mandatory = $true)][string]$Project,
    [switch]$DryRun,
    [switch]$Force,
    [switch]$Source,
    [switch]$KeepModules
)
$ErrorActionPreference = "Stop"
. "$PSScriptRoot\project_common.ps1"

$Project = (Resolve-Path $Project).Path.TrimEnd('\', '/')
if (-not (Test-Path (Join-Path $Project "mealkit.project"))) { Write-Error "$Project has no mealkit.project"; exit 1 }
if ($Project -ieq $MealKitEngine) { Write-Error "This is the engine repository itself - nothing to upgrade"; exit 1 }

$info = Read-ProjectFile $Project
$name = $info["name"]
if (-not $name) { Write-Error "mealkit.project has no name"; exit 1 }
$version = Get-MealKitVersion
$fromVersion = if ($info.Contains("engineVersion")) { $info["engineVersion"] } else { "(none)" }
Write-Host "Upgrading '$name' ($Project): engine $fromVersion -> $version$(if ($DryRun) { '  [dry run]' })"

$manifest = Read-TemplateManifest $Project
$newManifest = @{}
foreach ($k in @($manifest.Keys)) { if ($k -like "source\*") { $newManifest[$k] = $manifest[$k] } } # game code: only -Source changes it
$backup = Join-Path $Project (".upgrade_backup/" + (Get-Date -Format "yyyyMMdd-HHmmss"))
$changed = 0
$kept = 0
$merge = 0 # game code to merge by hand
$pinned = @() # engine modules a 0.9.1 line holds at a version

function Backup([string]$rel) {
    $src = Join-Rel $Project $rel
    if (-not (Test-Path $src)) { return }
    $dst = Join-Rel $backup $rel
    New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
    Copy-Item $src $dst -Force
}

function Report([string]$status, [string]$rel, [ConsoleColor]$color = "Gray") {
    Write-Host ("  {0,-9} {1}" -f $status, $rel) -ForegroundColor $color
}

# "<name> <project's version> -> <engine's>" when the project's copy of an engine module is older than this engine's, else ""
function Get-OlderEngineModule([string]$module) {
    $versions = @(foreach ($file in (Join-Path $Project "modules/$module/module.txt"), (Join-Path $MealKitEngine "modules/$module/module.txt")) {
            if ((Test-Path $file) -and ([IO.File]::ReadAllText($file, $MealKitUtf8) -match '(?m)^\s*version\s+(\d+(?:\.\d+)+)')) { [version]$Matches[1] }
        })
    if ($versions.Count -eq 2 -and $versions[0] -lt $versions[1]) { return "$module $($versions[0]) -> $($versions[1])" }
    return ""
}

# ---------------------------------------------------------------- Template files
foreach ($entry in (Get-RenderedTemplate $name).GetEnumerator()) {
    if ($info["view2d"] -eq "true" -and (Test-Unused2dFolder $entry.Key)) { continue }
    $rel = $entry.Key
    $new = $entry.Value
    $target = Join-Rel $Project $rel

    if ($rel -eq "mealkit.project") {
        # Keeps user values (name, scene, game.* etc.) and changes only the engine path and version.
        # Old "key=value" lines keep their format (an edited build.bat may only read the old format).
        $current = [IO.File]::ReadAllText($target, $MealKitUtf8)
        $lines = [Collections.Generic.List[string]]::new()
        $seenEngine = $false; $seenVersion = $false; $separator = " "
        $oldPreset = ""; $oldWithout = @(); $oldPins = @(); $oldOther = $false
        foreach ($line in ($current -split "`r?`n")) {
            if ($line -match '^\s*(engine|engineVersion)(\s*=\s*|\s+|$)') {
                $sep = if ($Matches[2] -match '=') { "=" } else { " " }
                $separator = $sep
                if ($Matches[1] -eq "engine") {
                    $old = ($line -replace '^\s*engine(\s*=\s*|\s+)', '').Trim() # a relative value stays relative
                    $keep = if ($old -match '^(?![A-Za-z]:|[\\/])\S') { $old } else { $MealKitEngine }
                    $lines.Add("engine$sep$keep"); $seenEngine = $true
                }
                else { $lines.Add("engineVersion$sep$version"); $seenVersion = $true }
            }
            elseif ($line -match '^\s*(enginePreset|engineModules|engineWithout|engineModuleVersion)(?:\s*=\s*|\s+)(.*)$') {
                $words = @($Matches[2].Trim() -split '\s+' | Where-Object { $_ })
                switch ($Matches[1]) {
                    "enginePreset" { $oldPreset = $words[0] }
                    "engineWithout" { $oldWithout += $words }
                    "engineModuleVersion" { if ($words.Count -ge 2) { $oldPins += , @($words[0], $words[1].TrimStart("v")) } }
                    default { } # engineModules only added to a preset; the copies below have every module
                }
                if ($Matches[1] -ne "enginePreset" -or $words[0] -ne "standard") { $oldOther = $true }
            }
            else { $lines.Add($line) }
        }
        while ($lines.Count -gt 0 -and $lines[$lines.Count - 1] -eq "") { $lines.RemoveAt($lines.Count - 1) }
        if (-not $seenEngine) { $lines.Add("engine$separator$MealKitEngine") }
        if (-not $seenVersion) { $lines.Add("engineVersion$separator$version") }
        # Engine 0.9.1's choice of engine modules → copies in modules/ like source modules (docs/ENGINE_MODULES.md "Module selection")
        $hasEngineCopies = @(Get-ChildItem (Join-Path $Project "modules") -Directory -ErrorAction SilentlyContinue |
            Where-Object { (Test-Path (Join-Path $_.FullName "module.txt")) -and (Select-String -LiteralPath (Join-Path $_.FullName "module.txt") -Pattern '^\s*type\s+engine\s*$' -Quiet) }).Count -gt 0
        # Only projects from before 0.9.2 (no copies yet, every engine module): since then none in modules/ is a choice (only the kernel)
        $beforeCopies = $true
        try { if ($fromVersion -ne "(none)") { $beforeCopies = [version]$fromVersion -lt [version]"0.9.2" } } catch { }
        if (-not $beforeCopies) { $hasEngineCopies = $true }
        if ($DryRun -and -not $hasEngineCopies) { Report "added" "modules (the standard engine modules)" Green }
        if (-not $hasEngineCopies -and -not $DryRun) {
            $tool = Join-Path $PSScriptRoot "module.ps1"
            $preset = if ($oldPreset) { $oldPreset } else { "standard" }
            & $MealKitPs -NoProfile -ExecutionPolicy Bypass -File $tool add -Preset $preset -Project $Project | Out-Null
            foreach ($w in $oldWithout) {
                foreach ($d in @(Get-ChildItem (Join-Path $Project "modules") -Directory | Where-Object { $_.Name -eq $w -or $_.Name -like "$w-*" })) {
                    & $MealKitPs -NoProfile -ExecutionPolicy Bypass -File $tool remove $d.Name -Project $Project -Force | Out-Null
                }
            }
            foreach ($pin in $oldPins) {
                $pinned += $pin[0]
                & $MealKitPs -NoProfile -ExecutionPolicy Bypass -File $tool update $pin[0] -To $pin[1] -Project $Project -Force | Out-Null
            }
            Report "added" "modules (engine modules$(if ($oldOther) { ', from the old enginePreset/engineWithout/engineModuleVersion lines' }))" Green
        }
        $merged = ($lines -join "`r`n") + "`r`n"
        if ($merged.Replace("`r`n", "`n") -ne $current.Replace("`r`n", "`n")) {
            Report "updated" $rel Green
            if (-not $DryRun) { Backup $rel; Write-TextFile $target $merged }
            $changed++
        } else { Report "same" $rel }
        continue
    }

    $newHash = Get-TextHash $new
    if (-not (Test-Path $target)) {
        Report "added" $rel Green
        if (-not $DryRun) { Write-TextFile $target $new }
        $newManifest[$rel] = $newHash
        $changed++
        continue
    }
    $current = [IO.File]::ReadAllText($target, $MealKitUtf8)
    $currentHash = Get-TextHash $current
    if ($currentHash -eq $newHash) {
        Report "same" $rel
        $newManifest[$rel] = $newHash
    } elseif ($Force -or ($manifest.Contains($rel) -and $manifest[$rel] -eq $currentHash)) {
        Report "updated" $rel Green
        if (-not $DryRun) { Backup $rel; Write-TextFile $target $new }
        $newManifest[$rel] = $newHash
        $changed++
    } elseif ($manifest.Contains($rel) -and $manifest[$rel] -eq $newHash) {
        # The template is unchanged and only the user edited it: nothing to do
        Report "custom" $rel
        $newManifest[$rel] = $manifest[$rel]
    } else {
        # Files the user edited (or old projects without a hash record): not overwritten, the new content is placed alongside
        $diff = Compare-Object ($current -split "`r?`n") ($new -split "`r?`n")
        Report "modified" "$rel  (kept; new template in $rel.new, $($diff.Count) line(s) differ. -Force to replace)" Yellow
        if (-not $DryRun) { Write-TextFile "$target.new" $new }
        if ($manifest.Contains($rel)) { $newManifest[$rel] = $manifest[$rel] }
        $kept++
    }
}

# ---------------------------------------------------------------- Format migrations
# 0.5.2: sound events assets/sounds.table (engine table) → assets/sounds.events (audio runtime mkaudio format, edited by MkAudio).
# Key names are the same, so "row <name>" becomes "event <name>" and the header/format line change. The table is kept in the backup and deleted
$oldSounds = Join-Path $Project "assets/sounds.table"
$newSounds = Join-Path $Project "assets/sounds.events"
if ((Test-Path $oldSounds) -and -not (Test-Path $newSounds)) {
    $out = [Collections.Generic.List[string]]::new()
    $out.Add('# MealKit audio events. Edit them in MkAudio or by hand: "event <name>" or "bus <name>", then "key value" lines.')
    $out.Add("@format audio-events 1")
    foreach ($line in [IO.File]::ReadAllLines($oldSounds, $MealKitUtf8)) {
        if ($line -match '^\s*(#|@format)') { continue }
        if ($line -match '^\s*row\s+(.*)$') { $out.Add("event $($Matches[1].Trim())"); continue }
        $out.Add($line)
    }
    Report "converted" "assets\sounds.table -> assets\sounds.events" Green
    if (-not $DryRun) {
        Write-TextFile $newSounds (($out -join "`n") + "`n")
        Backup "assets\sounds.table"
        Remove-Item $oldSounds -Force
    }
    $changed++
}

# 0.9.28: input.bindings, feedback.table, tables/animation.table and tables/cutscenes.table leave the table format for their own formats
# (docs/DECISIONS.md 2026-11-28): tools\convert_formats.ps1 does it for the project and its source modules, old files go to the backup.
$convertArgs = @{ Project = $Project; Backup = $backup }
if ($DryRun) { $convertArgs.DryRun = $true }
$convertOut = & "$PSScriptRoot\convert_formats.ps1" @convertArgs
$convertOut | Where-Object { $_ -notmatch '^convert_formats:' } | ForEach-Object { Write-Host $_ }
if (($convertOut | Select-Object -Last 1) -match '(\d+) file') { $changed += [int]$Matches[1] }

# ---------------------------------------------------------------- Game code (-Source)
if ($Source) {
    $template = Get-ProjectTemplate $Project
    # The sample version the project came from (.mealkit-template) and the one it moves to: the engine's locked sample, or the newest tag of its repo
    $from = Read-TemplateSample $Project
    if ($template -eq "sample") {
        if (-not $from) { Write-Error "This project was made from another sample repo, but .mealkit-template does not say which"; exit 1 }
        $sampleInfo = Resolve-TemplateSample "sample" $from.Url
    } elseif (-not (Test-FolderTemplate $template)) { $sampleInfo = Resolve-TemplateSample $template }
    else { $sampleInfo = $null }
    if ($sampleInfo) {
        $was = if ($from) { "$($from.Tag) ($($from.Commit.Substring(0, [Math]::Min(9, $from.Commit.Length))))" } else { "(not recorded)" }
        Write-Host "Sample $($sampleInfo.Name): $was -> $($sampleInfo.Tag) ($($sampleInfo.Commit.Substring(0, [Math]::Min(9, $sampleInfo.Commit.Length))))"
    }
    $sample = Get-SampleSource $name $template
    foreach ($dir in "sim", "view", "app") {
        $folder = Join-Path $Project "source/$dir"
        if (-not (Test-Path $folder)) { continue }
        $base = (Get-Item $folder).FullName # long form: TEMP paths may be 8.3 short paths, FullName below is always long
        Get-ChildItem $folder -Recurse -File | ForEach-Object {
            $rel = "source\$dir\" + (ConvertTo-RelKey $_.FullName.Substring($base.Length + 1))
            if ($sample.Contains($rel) -or $_.Extension -eq ".new") { return }
            if ($Force -or ($manifest.Contains($rel) -and $manifest[$rel] -eq (Get-TextHash ([IO.File]::ReadAllText($_.FullName, $MealKitUtf8))))) {
                Report "removed" $rel Yellow
                if (-not $DryRun) { Backup $rel; Remove-Item $_.FullName -Force }
                $newManifest.Remove($rel)
                $changed++
            } else {
                Report "yours" "$rel  (kept; not in the sample)"
                $kept++
            }
        }
    }
    foreach ($entry in $sample.GetEnumerator()) {
        $target = Join-Rel $Project $entry.Key
        $rel = $entry.Key
        $newHash = Get-TextHash $entry.Value
        $recorded = if ($manifest.Contains($rel)) { $manifest[$rel] } else { "" }
        $exists = Test-Path $target
        $currentHash = if ($exists) { Get-TextHash ([IO.File]::ReadAllText($target, $MealKitUtf8)) } else { "" }
        if ($currentHash -eq $newHash) {
            $newManifest[$rel] = $newHash
        } elseif ($Force -or $currentHash -eq $recorded) { # not edited, or new in the sample
            Report $(if ($exists) { "updated" } else { "added" }) $rel Green
            if (-not $DryRun) { Backup $rel; Write-TextFile $target $entry.Value }
            $newManifest[$rel] = $newHash
            $changed++
        } elseif (-not $exists) {
            Report "deleted" "$rel  (by you; not added again. -Force to add it)"
        } elseif ($recorded -eq $newHash) {
            Report "custom" $rel # only you changed it: nothing to merge
            $kept++
        } else {
            Report "modified" "$rel  (kept; the sample's version in $rel.new. -Force to replace)" Yellow
            if (-not $DryRun) { Write-TextFile "$target.new" $entry.Value }
            $merge++
            $kept++
        }
    }
    # Adds source modules used by the sample that the project lacks (existing modules are updated with tools\module.ps1 update)
    $engineModules = if (-not (Test-FolderTemplate $template)) { Join-Path (Get-TemplateSampleDir $template) "modules" } else { "" }
    if ($engineModules -and (Test-Path $engineModules)) {
        foreach ($m in Get-ChildItem $engineModules -Directory) {
            $target = Join-Path $Project "modules/$($m.Name)"
            if (Test-Path $target) { continue }
            Report "added" "modules\$($m.Name)" Green
            if (-not $DryRun) { New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null; Copy-Item $m.FullName $target -Recurse }
            $changed++
        }
    }
    # Adds only template assets that the project lacks (e.g. assets/game.tuning)
    foreach ($entry in (Get-SampleAssets $template).GetEnumerator()) {
        $rel = $entry.Key
        $target = Join-Rel $Project $rel
        if (-not (Test-Path $target)) {
            Report "added" $rel Green
            if (-not $DryRun) {
                New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null
                Copy-Item $entry.Value $target
            }
            $changed++
        }
    }
}

# ---------------------------------------------------------------- Engine modules
# An engine module copy belongs to the engine it came from: render 0.20.0 of engine 0.9.72 does not compile against the MkRender of 0.9.117
$moduleEdits = 0 # module files kept because you edited them
$updatedModules = @() # in a dry run: the ones it would update
if (-not $KeepModules) {
    foreach ($d in @(Get-ChildItem (Join-Path $Project "modules") -Directory -ErrorAction SilentlyContinue | Sort-Object Name)) {
        $record = Join-Path $d.FullName "module.files"
        if (-not (Test-Path $record) -or -not (Select-String -LiteralPath $record -Pattern '^source engine ' -Quiet)) { continue }
        $older = Get-OlderEngineModule $d.Name
        if (-not $older -or $pinned -contains $d.Name) { continue }
        if (-not $DryRun) {
            $copy = Join-Rel $backup "modules\$($d.Name)"
            New-Item -ItemType Directory -Force (Split-Path -Parent $copy) | Out-Null
            Copy-Item -LiteralPath $d.FullName $copy -Recurse -Force
        }
        $moduleArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", (Join-Path $PSScriptRoot "module.ps1"), "update", $d.Name, "-Project", $Project)
        if ($DryRun) { $moduleArgs += "-DryRun" }
        if ($Force) { $moduleArgs += "-Force" }
        $output = & $MealKitPs @moduleArgs
        if ($LASTEXITCODE -ne 0) {
            $output | ForEach-Object { Write-Host $_ }
            Write-Error "could not update the engine module $($d.Name) (the files from before are in $backup)"
            exit 1
        }
        $edited = @($output | Where-Object { "$_" -match '^\s*modified\s' })
        $moduleEdits += $edited.Count
        Report "updated" "modules\$older (engine module)" Green
        $updatedModules += $d.Name
        $edited | ForEach-Object { Write-Host "  $_" -ForegroundColor Yellow }
        $changed++
    }
}

if (-not $DryRun) { Write-TemplateManifest $Project $newManifest $(if ($Source -and $sampleInfo) { $sampleInfo } else { Read-TemplateSample $Project }) }
Write-Host "Done: $changed change(s), $kept locally modified file(s) kept$(if ((-not $DryRun) -and $changed -gt 0) { ". Backup: $backup" })"
if ($moduleEdits -gt 0) { Write-Host "$moduleEdits engine module file(s) you edited also changed in the engine: merge the .new files by hand, the code may not build until then" -ForegroundColor Yellow }
if ($merge -gt 0) { Write-Host "$merge game code file(s) you edited also changed in the sample: merge the .new files by hand, the code may not build until then" -ForegroundColor Yellow }
# What is still older: pinned, from your own folder or git address, or -KeepModules
$older = @(foreach ($d in @(Get-ChildItem (Join-Path $Project "modules") -Directory -ErrorAction SilentlyContinue)) {
        if ($updatedModules -notcontains $d.Name) { Get-OlderEngineModule $d.Name }
    }) | Where-Object { $_ }
$older = @($older)
if ($older.Count -gt 0) {
    Write-Host "$($older.Count) engine module(s) in modules/ are older than this engine's: $($older -join ', ')" -ForegroundColor Yellow
    Write-Host "Update them too: tools$($MealKitSep)module.ps1 update -Project `"$Project`" -All"
}
if ($changed -gt 0 -and -not $DryRun) { Write-Host "Rebuild the game code: $(if ($MealKitSep -eq "\") { "$Project\build.bat Editor" } else { "pwsh $Project/build.ps1 Editor" })" }
exit 0
