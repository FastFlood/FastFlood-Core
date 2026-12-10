<#
.SYNOPSIS
  Makes this computer trust the self-signed FastHazard certificate (new_signing_cert.ps1): its programs and installer
  then show Fast Hazard B.V. as the publisher, without the warning of an unknown publisher.

.DESCRIPTION
  Adds the public part (.cer) to the trusted root certificates and the trusted publishers. -AllUsers for every user of
  the computer (as administrator), else for this user only. -Remove takes it out again.
  Only for computers of people who know where the certificate comes from: a trusted root can sign anything.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\windows\trust_signing_cert.ps1 -CerFile fasthazard_signing.cer
#>
param(
    [Parameter(Mandatory = $true)][string]$CerFile,
    [switch]$AllUsers,
    [switch]$Remove
)
$ErrorActionPreference = "Stop"
$scope = if ($AllUsers) { "LocalMachine" } else { "CurrentUser" }
$cert = New-Object System.Security.Cryptography.X509Certificates.X509Certificate2((Resolve-Path $CerFile).Path)
foreach ($store in @("Root", "TrustedPublisher")) {
    $path = "Cert:\$scope\$store"
    if ($Remove) {
        Get-ChildItem $path | Where-Object { $_.Thumbprint -eq $cert.Thumbprint } | Remove-Item
        Write-Host "Removed from $path"
    } else {
        Import-Certificate -FilePath $CerFile -CertStoreLocation $path | Out-Null
        Write-Host "Trusted in $path"
    }
}
Write-Host "Certificate: $($cert.Subject), thumbprint $($cert.Thumbprint)"
