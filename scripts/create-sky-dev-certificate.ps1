[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

# Local testing only. This certificate is NOT publicly trusted and does not
# remove SmartScreen warnings on a recipient's machine. Never add it to the
# machine-wide Trusted Root store merely to silence Windows warnings.
$certificate = New-SelfSignedCertificate `
    -Type CodeSigningCert `
    -Subject 'CN=SkyNox' `
    -CertStoreLocation 'Cert:\CurrentUser\My' `
    -KeyAlgorithm RSA `
    -KeyLength 3072 `
    -HashAlgorithm SHA256 `
    -KeyExportPolicy NonExportable `
    -NotAfter (Get-Date).AddYears(2)

Write-Host 'Created a local-only, self-signed SkyNox development certificate.'
Write-Host "Thumbprint: $($certificate.Thumbprint)"
Write-Host 'Not a trusted Windows release certificate; do not distribute as a trusted release.'
