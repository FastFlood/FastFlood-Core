<#
.SYNOPSIS
  Makes a self-signed code signing certificate for FastHazard in the certificate store of this user, and prints its
  thumbprint for CMake (cmake/WindowsSigning.cmake: -DFH_SIGN_CERT_THUMBPRINT=<thumbprint>).

.DESCRIPTION
  The private key stays in the store of this user (Cert:\CurrentUser\My); signtool uses it by its thumbprint, without a
  file or password. -ExportPfx also writes it as a .pfx (for another computer or CI; keep it out of the repository, in
  private/secrets/), with a password that is asked for. The public part (.cer) is written next to it, for
  trust_signing_cert.ps1 on the computers that should trust the signature.

  A self-signed certificate shows that a file is unchanged since it was signed, on the computers that trust it. For
  everyone else Windows still says "unknown publisher" (SmartScreen): that needs a certificate of a certificate
  authority.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\windows\new_signing_cert.ps1
  powershell -ExecutionPolicy Bypass -File tools\windows\new_signing_cert.ps1 -ExportPfx ..\FastFlood-Core-Private\private\secrets\fasthazard_signing.pfx
#>
param(
    [string]$Subject = "CN=Fast Hazard B.V., O=Fast Hazard B.V., C=NL",
    [int]$Years = 3,
    [string]$ExportPfx = "",
    [string]$CerFile = "fasthazard_signing.cer"
)
$ErrorActionPreference = "Stop"

$cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $Subject `
    -CertStoreLocation "Cert:\CurrentUser\My" -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 `
    -KeyUsage DigitalSignature -KeyExportPolicy Exportable -NotAfter (Get-Date).AddYears($Years) `
    -FriendlyName "FastHazard code signing (self-signed)"

Export-Certificate -Cert $cert -FilePath $CerFile | Out-Null
Write-Host "Certificate: $($cert.Subject), valid until $($cert.NotAfter.ToString('yyyy-MM-dd'))"
Write-Host "Public part: $((Resolve-Path $CerFile).Path) (trust_signing_cert.ps1 on the computers that should trust it)"

if ($ExportPfx -ne "") {
    $pw = Read-Host -AsSecureString "Password for the .pfx"
    Export-PfxCertificate -Cert $cert -FilePath $ExportPfx -Password $pw | Out-Null
    Write-Host "Private key: $ExportPfx (keep it out of the repository; signtool reads its password from FH_SIGN_PASSWORD)"
}

Write-Host ""
Write-Host "For CMake:  -DFH_SIGN_CERT_THUMBPRINT=$($cert.Thumbprint)"
