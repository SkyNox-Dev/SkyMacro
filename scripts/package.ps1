[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$binary = Join-Path $project 'build/Release/SkyMacro.exe'
$dist = Join-Path $project 'dist'
$name = 'SkyMacro-0.9.0-win-x64'
$staging = Join-Path $dist $name
$archive = Join-Path $dist "$name.zip"

if (-not (Test-Path -LiteralPath $binary -PathType Leaf)) {
    throw 'Build SkyMacro.exe first.'
}
if ((Test-Path -LiteralPath $staging) -or (Test-Path -LiteralPath $archive)) {
    throw 'Release destination already exists. No existing package will be overwritten.'
}
New-Item -ItemType Directory -Path $dist -Force | Out-Null
New-Item -ItemType Directory -Path $staging | Out-Null
Copy-Item -LiteralPath $binary -Destination (Join-Path $staging 'SkyMacro.exe')
Copy-Item -LiteralPath (Join-Path $project 'README.md') -Destination $staging
[IO.Directory]::CreateDirectory((Join-Path $staging 'assets')) | Out-Null
Copy-Item -LiteralPath (Join-Path $project 'assets/SkyMacro.png') -Destination (Join-Path $staging 'assets/SkyMacro.png')
Copy-Item -LiteralPath (Join-Path $project 'LICENSE') -Destination $staging
Copy-Item -LiteralPath (Join-Path $project 'THIRD-PARTY-NOTICES.txt') -Destination $staging

$stagedBinary = Join-Path $staging 'SkyMacro.exe'
$hash = (Get-FileHash -LiteralPath $stagedBinary -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  SkyMacro.exe" | Set-Content -LiteralPath (Join-Path $staging 'SHA256SUMS.txt') -Encoding ascii
Compress-Archive -LiteralPath $staging -DestinationPath $archive -CompressionLevel Optimal
if (-not (Test-Path -LiteralPath $archive -PathType Leaf)) {
    throw 'Archive creation failed.'
}
Write-Host "Portable package: $archive"
Write-Host "Unsigned SHA256: $hash"
