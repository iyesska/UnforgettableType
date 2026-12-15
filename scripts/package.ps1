#Requires -Version 5.1
<#
    Builds the portable folder, its zip and SHA256SUMS.txt. There is no installer:
    Unforgettable Type 0.1.x ships as a portable ZIP only.

    Examples:
        powershell -ExecutionPolicy Bypass -File scripts\package.ps1
        powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
        powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -Version 0.2.0
#>
param(
    [string]$Version = '',
    [switch]$SkipBuild,
    [switch]$NoZip
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$releaseBin = Join-Path $root 'build\release\bin'
$dist = Join-Path $root 'dist'

function Write-Step([string]$message) {
    Write-Host "==> $message" -ForegroundColor Cyan
}

function Get-ProjectVersion {
    $cmake = Join-Path $root 'CMakeLists.txt'
    $content = Get-Content -LiteralPath $cmake -Raw
    if ($content -notmatch 'project\(\s*UnforgettableType\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
        throw 'Could not read the version from CMakeLists.txt.'
    }
    return $Matches[1]
}

if (-not $Version) {
    $Version = Get-ProjectVersion
}
if ($Version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+([-.][0-9A-Za-z.-]+)?$') {
    throw "Unsupported version '$Version'."
}

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'build.ps1') -Configuration Release -Test
    if ($LASTEXITCODE -ne 0) {
        throw "The Release build failed with exit code $LASTEXITCODE."
    }
}

$exe = Join-Path $releaseBin 'UnforgettableType.exe'
if (-not (Test-Path -LiteralPath $exe)) {
    throw "UnforgettableType.exe was not found in $releaseBin. Build Release first."
}

New-Item -ItemType Directory -Path $dist -Force | Out-Null
$stageName = "UnforgettableType-$Version-portable-x64"
$stage = Join-Path $dist $stageName
if (Test-Path -LiteralPath $stage) {
    Write-Step "Removing the previous stage $stage"
    Remove-Item -LiteralPath $stage -Recurse -Force
}
New-Item -ItemType Directory -Path $stage -Force | Out-Null

Write-Step "Staging the portable build in $stage"
Copy-Item -LiteralPath $exe -Destination $stage -Force

$documents = @(
    @{ Source = (Join-Path $root 'README.md'); Target = 'README.md' },
    @{ Source = (Join-Path $root 'CHANGELOG.md'); Target = 'CHANGELOG.md' },
    @{ Source = (Join-Path $root 'LICENSE'); Target = 'LICENSE' }
)
foreach ($document in $documents) {
    if (Test-Path -LiteralPath $document.Source) {
        Copy-Item -LiteralPath $document.Source -Destination (Join-Path $stage $document.Target) -Force
    }
}

$licenses = Join-Path $stage 'licenses'
New-Item -ItemType Directory -Path $licenses -Force | Out-Null
$thirdPartyLicenses = @(
    @{ Source = (Join-Path $root 'assets\fonts\OFL.txt'); Target = 'Manrope-OFL.txt' }
)
foreach ($license in $thirdPartyLicenses) {
    if (Test-Path -LiteralPath $license.Source) {
        Copy-Item -LiteralPath $license.Source -Destination (Join-Path $licenses $license.Target) -Force
    } else {
        throw "Required license file $($license.Source) was not found."
    }
}

Write-Host ("    {0} files, {1:N2} MB" -f (Get-ChildItem -LiteralPath $stage -Recurse -File).Count,
    ((Get-ChildItem -LiteralPath $stage -Recurse -File | Measure-Object Length -Sum).Sum / 1MB))

$zip = Join-Path $dist "$stageName.zip"
if ($NoZip) {
    Write-Warning '-NoZip was given; the checksum file was not updated.'
} else {
    if (Test-Path -LiteralPath $zip) {
        Remove-Item -LiteralPath $zip -Force
    }
    Write-Step "Compressing $zip"
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal
    if (-not (Test-Path -LiteralPath $zip)) {
        throw "The archive $zip was not created."
    }
    Write-Host ("    {0:N2} MB" -f ((Get-Item -LiteralPath $zip).Length / 1MB))

    $checksum = Join-Path $dist 'SHA256SUMS.txt'
    $artifactHash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    $line = "$artifactHash  $(Split-Path -Leaf $zip)"
    Write-Step "Writing $checksum"
    [System.IO.File]::WriteAllLines($checksum, @($line), (New-Object System.Text.UTF8Encoding($false)))
    Write-Host "    $line"
}

Write-Step 'Artifacts'
Get-ChildItem -LiteralPath $dist -File | Sort-Object Name |
    ForEach-Object { Write-Host ("    {0}  ({1:N2} MB)" -f $_.Name, ($_.Length / 1MB)) }
