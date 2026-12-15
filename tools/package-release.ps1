<#
Packages Native Studio plugins and extensions into two GitHub release folders:

    dist/plugins-v<N>/       all language plugins   + index.json (with SHA-256 per binary)
    dist/extensions-v<N>/    all native extensions  + index.json (with SHA-256 per binary)

Run it once per platform against that platform's build tree. Running it again with the same
-Version merges the new platform's binaries into the existing index.json.

  powershell -File tools/package-release.ps1 -Version 1 -BuildDir work/build-mingw

Versions are kept. Each binary is written twice: under its plain name (what older Native Studio
builds read as "the latest") and under a versioned name (language_python-2.2.1-windows.dll) that is
never overwritten. The index entry describes the newest version and lists older ones in "history", so
a Native Studio can pick the newest version it is compatible with ("minHostVersion").

Only plugins/extensions whose version is new are written. The files to upload are listed in
dist/<stream>/upload.txt (new files plus index.json) - upload just those:

  gh release upload plugins-v2 <files from upload.txt> --clobber --repo AnFa222/native-studio

Then create the two releases (tags plugins-v<N> and extensions-v<N>) the first time, and upload.
#>
param(
    [Parameter(Mandatory)] [string] $Version,
    [string] $BuildDir = "work/build-mingw",
    [string] $OutDir = "dist"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root $BuildDir
$platform = if ($IsLinux) { "linux" } elseif ($IsMacOS) { "macos" } else { "windows" }
$ext = @{ windows = ".dll"; linux = ".so"; macos = ".dylib" }[$platform]

function Get-Hash($path) { (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash.ToLower() }
# Windows PowerShell 5.1 has no ConvertFrom-Json -AsHashtable, so convert by hand.
function ConvertTo-PlainData($value) {
    if ($value -is [System.Management.Automation.PSCustomObject]) {
        $table = @{}
        foreach ($property in $value.PSObject.Properties) { $table[$property.Name] = ConvertTo-PlainData $property.Value }
        return $table
    }
    if ($value -is [System.Array]) { return @($value | ForEach-Object { ConvertTo-PlainData $_ }) }
    return $value
}
function Read-Index($path, $key) {
    if (Test-Path $path) {
        $index = ConvertTo-PlainData (Get-Content $path -Raw | ConvertFrom-Json)
        $index[$key] = @($index[$key])
        return $index
    }
    return @{ schemaVersion = 2; $key = @() }
}
# Qt's JSON parser rejects a UTF-8 byte-order mark, so write without one.
function Write-Json($path, $data) {
    $text = $data | ConvertTo-Json -Depth 8
    [System.IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding $false))
}
# Adds $entry (the newest version) to the index. The entry it replaces is kept in "history" when its
# files have versioned names. Returns $false when the same version was already published.
function Test-Published($index, $key, $id, $version, $platform) {
    $existing = @($index[$key] | Where-Object { $_.id -eq $id })
    return ($existing.Count -gt 0 -and $existing[0].version -eq $version -and $existing[0].binaries.ContainsKey($platform))
}
function Merge-Entry($index, $key, $entry, $platform) {
    $list = @($index[$key] | Where-Object { $_.id -ne $entry.id })
    $existing = @($index[$key] | Where-Object { $_.id -eq $entry.id })
    $history = @()
    if ($existing.Count -gt 0) {
        $old = $existing[0]
        if ($old.history) { $history = @($old.history) }
        if ($old.version -eq $entry.version) {
            # Same version, another platform: keep the other platforms' binaries.
            foreach ($p in $old.binaries.Keys) { if (-not $entry.binaries.ContainsKey($p)) { $entry.binaries[$p] = $old.binaries[$p] } }
        } elseif ($old.versioned) {
            $snapshot = @{ version = $old.version; minHostVersion = $old.minHostVersion; binaries = $old.versioned.binaries }
            if ($old.versioned.manifest) { $snapshot.manifest = $old.versioned.manifest }
            $history = @($history | Where-Object { $_.version -ne $old.version }) + $snapshot
        }
    }
    if ($history.Count -gt 0) { $entry.history = $history }
    $index[$key] = $list + $entry
}

# ---- plugins ---------------------------------------------------------------------------
$pluginOut = Join-Path (Join-Path $root $OutDir) "plugins-v$Version"
New-Item -ItemType Directory -Force $pluginOut | Out-Null
$pluginIndexPath = Join-Path $pluginOut "index.json"
$pluginIndex = Read-Index $pluginIndexPath "plugins"
$upload = New-Object System.Collections.Generic.List[string]
foreach ($json in Get-ChildItem (Join-Path $root "plugins") -Recurse -Filter "*plugin.json") {
    $meta = Get-Content $json.FullName -Raw | ConvertFrom-Json
    $name = $json.Directory.Name
    $binary = Join-Path $build "plugins/languages/language_$name$ext"
    if (-not (Test-Path $binary)) { Write-Warning "skip plugin $name (no $binary)"; continue }
    $id = "dev.nativestudio.language.$name"
    if (Test-Published $pluginIndex "plugins" $id $meta.version $platform) { continue }   # nothing new
    $file = "language_$name-$platform$ext"
    $versionedFile = "language_$name-$($meta.version)-$platform$ext"
    Copy-Item $binary (Join-Path $pluginOut $file) -Force
    Copy-Item $binary (Join-Path $pluginOut $versionedFile) -Force
    $upload.Add($file); $upload.Add($versionedFile)
    $hash = Get-Hash $binary
    $entry = @{
        id = $id; name = $meta.name; version = $meta.version; minHostVersion = $meta.minHostVersion
        description = $meta.description; extensions = @($meta.extensions)
        binaries = @{ $platform = @{ file = $file; sha256 = $hash; installAs = "language_$name$ext" } }
        versioned = @{ binaries = @{ $platform = @{ file = $versionedFile; sha256 = $hash; installAs = "language_$name$ext" } } }
    }
    Merge-Entry $pluginIndex "plugins" $entry $platform
}
Write-Json $pluginIndexPath $pluginIndex
$upload.Add("index.json")
[System.IO.File]::WriteAllLines((Join-Path $pluginOut "upload.txt"), [string[]]$upload.ToArray())

# ---- extensions ------------------------------------------------------------------------
$extOut = Join-Path (Join-Path $root $OutDir) "extensions-v$Version"
New-Item -ItemType Directory -Force $extOut | Out-Null
$extIndexPath = Join-Path $extOut "index.json"
$extIndex = Read-Index $extIndexPath "extensions"
$upload = New-Object System.Collections.Generic.List[string]
foreach ($manifestFile in Get-ChildItem (Join-Path $root "extensions") -Recurse -Filter "extension.json") {
    $m = Get-Content $manifestFile.FullName -Raw | ConvertFrom-Json
    $binaryName = if ($m.binary -is [string]) { $m.binary } else { $m.binary.$platform }
    $binary = Get-ChildItem (Join-Path $build "extensions") -Recurse -Filter $binaryName | Select-Object -First 1
    if (-not $binary) { Write-Warning "skip extension $($m.id) (no $binaryName)"; continue }
    if (Test-Published $extIndex "extensions" $m.id $m.version $platform) { continue }   # nothing new
    $base = [System.IO.Path]::GetFileNameWithoutExtension($binaryName)
    $binaryExt = [System.IO.Path]::GetExtension($binaryName)
    $versionedBinary = "$base-$($m.version)$binaryExt"
    Copy-Item $binary.FullName (Join-Path $extOut $binaryName) -Force
    Copy-Item $binary.FullName (Join-Path $extOut $versionedBinary) -Force
    $manifestAsset = "$($m.id).json"
    $versionedManifest = "$($m.id)-$($m.version).json"
    Copy-Item $manifestFile.FullName (Join-Path $extOut $manifestAsset) -Force
    Copy-Item $manifestFile.FullName (Join-Path $extOut $versionedManifest) -Force
    foreach ($f in @($binaryName, $versionedBinary, $manifestAsset, $versionedManifest)) { $upload.Add($f) }
    $binHash = Get-Hash $binary.FullName
    $manHash = Get-Hash $manifestFile.FullName
    $entry = @{
        id = $m.id; name = $m.name; version = $m.version; description = $m.description
        author = $m.author; permissions = @($m.permissions)
        minHostVersion = $m.minHostVersion
        manifest = @{ file = $manifestAsset; sha256 = $manHash }
        binaries = @{ $platform = @{ file = $binaryName; sha256 = $binHash } }
        versioned = @{
            manifest = @{ file = $versionedManifest; sha256 = $manHash }
            binaries = @{ $platform = @{ file = $versionedBinary; sha256 = $binHash } }
        }
    }
    Merge-Entry $extIndex "extensions" $entry $platform
}
Write-Json $extIndexPath $extIndex
$upload.Add("index.json")
[System.IO.File]::WriteAllLines((Join-Path $extOut "upload.txt"), [string[]]$upload.ToArray())
Write-Host "Wrote $pluginOut and $extOut (files to upload are listed in each upload.txt)"
