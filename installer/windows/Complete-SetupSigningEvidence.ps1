[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$SetupPath,
    [Parameter(Mandatory = $true)][string]$EvidencePath,
    [Parameter(Mandatory = $true)][string]$ChecksumPath,
    [Parameter(Mandatory = $true)][string]$ExpectedThumbprint
)

$ErrorActionPreference = "Stop"
$setup = Get-Item -LiteralPath $SetupPath
$evidenceFile = Get-Item -LiteralPath $EvidencePath
$checksumFile = Get-Item -LiteralPath $ChecksumPath

$signature = Get-AuthenticodeSignature -LiteralPath $setup.FullName
if ($signature.Status -ne "Valid" -or -not $signature.SignerCertificate) {
    throw "BIO-EMS Setup Authenticode signature is not trusted: $($signature.Status)"
}
if ($signature.SignerCertificate.Thumbprint -ne $ExpectedThumbprint) {
    throw "BIO-EMS Setup signer thumbprint does not match the approved pilot certificate"
}

$signedHash = (Get-FileHash -LiteralPath $setup.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
$evidence = Get-Content -LiteralPath $evidenceFile.FullName -Raw | ConvertFrom-Json
$unsignedHash = [string]$evidence.setupSha256
if ($unsignedHash.Length -ne 64 -or $unsignedHash -notmatch "^[a-f0-9]+") {
    throw "Unsigned compiler-output SHA-256 is missing or malformed in build evidence"
}

$checksumLine = (Get-Content -LiteralPath $checksumFile.FullName -Raw).Trim()
$expectedChecksumLine = "$signedHash  $($setup.Name)"
if ($checksumLine -ne $expectedChecksumLine) {
    throw "SHA256SUMS.txt does not match the final signed Setup executable"
}

$evidence | Add-Member -NotePropertyName signedSetupSha256 -NotePropertyValue $signedHash -Force
$evidence | Add-Member -NotePropertyName signatureStatus -NotePropertyValue "Valid" -Force
$evidence | Add-Member -NotePropertyName signerThumbprint -NotePropertyValue $signature.SignerCertificate.Thumbprint -Force
$evidence | Add-Member -NotePropertyName signedAt -NotePropertyValue ((Get-Date).ToUniversalTime().ToString("o")) -Force
$encoding = New-Object System.Text.UTF8Encoding($false)
[IO.File]::WriteAllText($evidenceFile.FullName, ($evidence | ConvertTo-Json -Depth 8), $encoding)

$verified = Get-Content -LiteralPath $evidenceFile.FullName -Raw | ConvertFrom-Json
$actualHash = (Get-FileHash -LiteralPath $setup.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
if ($verified.signedSetupSha256 -ne $actualHash -or
    $verified.signatureStatus -ne "Valid" -or
    $verified.signerThumbprint -ne $ExpectedThumbprint -or
    $actualHash -ne $signedHash) {
    throw "Final signed Setup evidence failed independent consistency verification"
}
Write-Host "BIO-EMS final signed Setup evidence verification: PASS"
