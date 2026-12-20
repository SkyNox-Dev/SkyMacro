[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[A-Fa-f0-9 ]{40,79}$')]
    [string]$CertificateThumbprint,
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^https?://')]
    [string]$TimestampUrl
)

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$binary = Join-Path $project 'build/Release/SkyMacro.exe'
if (-not (Test-Path -LiteralPath $binary -PathType Leaf)) {
    throw 'Build SkyMacro.exe before signing.'
}
$signTool = Get-Command signtool.exe -ErrorAction Stop
$thumbprint = $CertificateThumbprint.Replace(' ', '').ToUpperInvariant()
$certificate = Get-Item -LiteralPath "Cert:\CurrentUser\My\$thumbprint" -ErrorAction Stop
if (-not $certificate.HasPrivateKey) { throw 'The signing certificate has no accessible private key.' }
if ($certificate.NotBefore -gt (Get-Date) -or $certificate.NotAfter -lt (Get-Date)) {
    throw 'Signing certificate is outside its validity period.'
}
& $signTool.Source sign /sha1 $thumbprint /fd SHA256 /tr $TimestampUrl /td SHA256 /d 'SkyMacro' $binary
if ($LASTEXITCODE -ne 0) { throw 'Authenticode signing failed.' }
& $signTool.Source verify /pa /all /v $binary
if ($LASTEXITCODE -ne 0) { throw 'Authenticode verification failed.' }
$signature = Get-AuthenticodeSignature -LiteralPath $binary
if ($signature.Status -ne 'Valid') { throw "Signature is not trusted: $($signature.Status)" }
$hash = Get-FileHash -LiteralPath $binary -Algorithm SHA256
Write-Host "Signed: $binary"
Write-Host "SHA256: $($hash.Hash)"
