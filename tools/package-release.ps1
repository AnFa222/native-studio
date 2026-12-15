<#
Packages Native Studio plugins and extensions into two GitHub release folders:

    dist/plugins-v<N>/       all language plugins   + index.json (with SHA-256 per binary)
    dist/extensions-v<N>/    all native extensions  + index.json (with SHA-256 per binary)

Run it once per platform against that platform's build tree. Running it again with the same
-Version merges the new platform's binaries into the existing index.json.

  powershell -File tools/package-release.ps1 -Version 1 -BuildDir work/build-mingw

Then create the two releases (tags plugins-v<N> and extensions-v<N>) and upload every file in
each folder as release assets.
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
function Merge-Entry($index, $key, $entry) {
    $list = @($index[$key] | Where-Object { $_.id -ne $entry.id })
    $existing = @($index[$key] | Where-Object { $_.id -eq $entry.id })
    if ($existing.Count -gt 0) {
        foreach ($p in $existing[0].binaries.Keys) {
            if (-not $entry.binaries.ContainsKey($p)) { $entry.binaries[$p] = $existing[0].binaries[$p] }
        }
    }
    $index[$key] = $list + $entry
}

# ---- plugins ---------------------------------------------------------------------------
$pluginOut = Join-Path (Join-Path $root $OutDir) "plugins-v$Version"
New-Item -ItemType Directory -Force $pluginOut | Out-Null
$pluginIndexPath = Join-Path $pluginOut "index.json"
$pluginIndex = Read-Index $pluginIndexPath "plugins"
foreach ($json in Get-ChildItem (Join-Path $root "plugins") -Recurse -Filter "*plugin.json") {
    $meta = Get-Content $json.FullName -Raw | ConvertFrom-Json
    $name = $json.Directory.Name
    $binary = Join-Path $build "plugins/languages/language_$name$ext"
    if (-not (Test-Path $binary)) { Write-Warning "skip plugin $name (no $binary)"; continue }
    $file = "language_$name-$platform$ext"
    Copy-Item $binary (Join-Path $pluginOut $file) -Force
    Merge-Entry $pluginIndex "plugins" @{
        id = "dev.nativestudio.language.$name"; name = $meta.name; version = $meta.version
        description = $meta.description; extensions = @($meta.extensions)
        binaries = @{ $platform = @{ file = $file; sha256 = (Get-Hash $binary) } }
    }
}
Write-Json $pluginIndexPath $pluginIndex

# ---- extensions ------------------------------------------------------------------------
$extOut = Join-Path (Join-Path $root $OutDir) "extensions-v$Version"
New-Item -ItemType Directory -Force $extOut | Out-Null
$extIndexPath = Join-Path $extOut "index.json"
$extIndex = Read-Index $extIndexPath "extensions"
foreach ($manifestFile in Get-ChildItem (Join-Path $root "extensions") -Recurse -Filter "extension.json") {
    $m = Get-Content $manifestFile.FullName -Raw | ConvertFrom-Json
    $binaryName = if ($m.binary -is [string]) { $m.binary } else { $m.binary.$platform }
    $binary = Get-ChildItem (Join-Path $build "extensions") -Recurse -Filter $binaryName | Select-Object -First 1
    if (-not $binary) { Write-Warning "skip extension $($m.id) (no $binaryName)"; continue }
    Copy-Item $binary.FullName (Join-Path $extOut $binaryName) -Force
    $manifestAsset = "$($m.id).json"
    Copy-Item $manifestFile.FullName (Join-Path $extOut $manifestAsset) -Force
    Merge-Entry $extIndex "extensions" @{
        id = $m.id; name = $m.name; version = $m.version; description = $m.description
        author = $m.author; permissions = @($m.permissions)
        minHostVersion = $m.minHostVersion
        manifest = @{ file = $manifestAsset; sha256 = (Get-Hash $manifestFile.FullName) }
        binaries = @{ $platform = @{ file = $binaryName; sha256 = (Get-Hash $binary.FullName) } }
    }
}
Write-Json $extIndexPath $extIndex
Write-Host "Wrote $pluginOut and $extOut"
