[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RepositoryRoot,
    [Parameter(Mandatory = $true)]
    [string]$VendorCache,
    [Parameter(Mandatory = $true)]
    [string]$FirmwarePackageDirectory,
    [Parameter(Mandatory = $true)]
    [string]$SimFirmwarePackageDirectory,
    [Parameter(Mandatory = $true)]
    [string]$StagingDirectory,
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[a-f0-9]{40}$')]
    [string]$SourceCommit,
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$')]
    [string]$BuildTimestamp,
    [ValidateSet("Pilot", "Production")]
    [string]$ReleaseChannel = "Production",
    [string]$OwnerTrustKeyring,
    [string]$AdminRecoveryTrustKeyring = $env:BIOEMS_ADMIN_RECOVERY_BUILD_TRUST_PATH
)

$ErrorActionPreference = "Stop"
$fixedTimestamp = [DateTimeOffset]::Parse("2000-01-01T00:00:00Z")
$scriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$repository = [System.IO.Path]::GetFullPath($RepositoryRoot)
$vendor = [System.IO.Path]::GetFullPath($VendorCache)
$firmwarePackage = [System.IO.Path]::GetFullPath($FirmwarePackageDirectory)
$simFirmwarePackage = [System.IO.Path]::GetFullPath($SimFirmwarePackageDirectory)
$staging = [System.IO.Path]::GetFullPath($StagingDirectory)

$firmwareManifestPath = Join-Path $firmwarePackage "manifest.json"
if (-not (Test-Path -LiteralPath $firmwareManifestPath -PathType Leaf)) {
    throw "ESP32-S3 firmware package manifest is missing"
}
$firmwareContract = & (Join-Path $scriptRoot "Read-ControllerFirmwareContract.ps1") -RepositoryRoot $repository
$firmwareManifest = Get-Content -LiteralPath $firmwareManifestPath -Raw | ConvertFrom-Json
# Reject independently rebuilt Main images unless their governed manifest proves reproducible-build mode.
if (
    $firmwareManifest.schemaVersion -ne 1 -or
    $firmwareManifest.target -ne "esp32s3" -or
    $firmwareManifest.sourceCommit -ne $SourceCommit -or
    $firmwareManifest.firmwareVersion -ne $firmwareContract.firmwareVersion -or
    $firmwareManifest.protocolVersion -ne $firmwareContract.protocolVersion -or
    $firmwareManifest.bindingSchemaVersion -ne $firmwareContract.bindingSchemaVersion -or
    $firmwareManifest.reproducibleBuild -ne $true -or
    -not $firmwareManifest.segments -or
    $firmwareManifest.segments.Count -lt 1
) {
    throw "ESP32-S3 firmware package manifest does not match the Pilot contract"
}
foreach ($segment in $firmwareManifest.segments) {
    if (
        $segment.file -notmatch '^[a-zA-Z0-9._-]+$' -or
        $segment.sha256 -notmatch '^[a-f0-9]{64}$'
    ) {
        throw "ESP32-S3 firmware package contains an invalid segment entry"
    }
    $segmentPath = Join-Path $firmwarePackage $segment.file
    if (-not (Test-Path -LiteralPath $segmentPath -PathType Leaf)) {
        throw "ESP32-S3 firmware package segment is missing"
    }
    $segmentHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $segmentPath).Hash.ToLowerInvariant()
    if ($segmentHash -ne $segment.sha256) {
        throw "ESP32-S3 firmware package segment checksum mismatch"
    }
}

$simManifestPath = Join-Path $simFirmwarePackage "manifest.json"
if (-not (Test-Path -LiteralPath $simManifestPath -PathType Leaf)) {
    throw "SIM-D4 Nano firmware package manifest is missing"
}
$simManifest = Get-Content -LiteralPath $simManifestPath -Raw | ConvertFrom-Json
$simManifestFields = @("schemaVersion", "target", "firmwareVersion", "hexFile", "sha256", "baud")
if (@(Compare-Object -ReferenceObject $simManifestFields -DifferenceObject @($simManifest.PSObject.Properties.Name) -CaseSensitive).Count -ne 0) {
    throw "SIM-D4 Nano manifest field set does not match the installed provisioner schema"
}
if ($simManifest.schemaVersion -ne 1 -or $simManifest.target -ne "atmega328p-nano" -or
    $simManifest.firmwareVersion -ne "0.1.0-bench.2" -or $simManifest.baud -ne 57600 -or
    $simManifest.hexFile -ne "sim.hex" -or $simManifest.sha256 -notmatch '^[a-f0-9]{64}$') {
    throw "SIM-D4 Nano firmware manifest does not match the bench contract"
}
$simHex = Join-Path $simFirmwarePackage $simManifest.hexFile
if (-not (Test-Path -LiteralPath $simHex -PathType Leaf) -or
    (Get-FileHash -Algorithm SHA256 -LiteralPath $simHex).Hash.ToLowerInvariant() -ne $simManifest.sha256) {
    throw "SIM-D4 Nano firmware checksum mismatch"
}

if ($ReleaseChannel -eq "Production" -and [string]::IsNullOrWhiteSpace($OwnerTrustKeyring)) {
    $OwnerTrustKeyring = Join-Path $repository "installer\\windows\\manufacturer-owner-trust.json"
}

if ([string]::IsNullOrWhiteSpace($AdminRecoveryTrustKeyring)) {
    $approvedRecoveryTrust = Join-Path $repository "installer/windows/manufacturer-admin-recovery-trust.json"
    if (Test-Path -LiteralPath $approvedRecoveryTrust -PathType Leaf) {
        $AdminRecoveryTrustKeyring = $approvedRecoveryTrust
    }
}

if ($staging -eq [System.IO.Path]::GetPathRoot($staging) -or $staging -eq $repository) {
    throw "Unsafe staging directory"
}
if (Test-Path -LiteralPath $staging) {
    Remove-Item -LiteralPath $staging -Recurse -Force
}
New-Item -ItemType Directory -Path (Join-Path $staging "payload") -Force | Out-Null

$ownerTrustArtifact = $null
if ($ReleaseChannel -eq "Production") {
    if ([string]::IsNullOrWhiteSpace($OwnerTrustKeyring)) {
        throw "Production staging requires an owner commissioning trust keyring"
    }
    $keyringPath = [System.IO.Path]::GetFullPath($OwnerTrustKeyring)
    if (-not (Test-Path -LiteralPath $keyringPath -PathType Leaf)) {
        throw "Owner commissioning trust keyring was not found"
    }
    $keyring = Get-Content -LiteralPath $keyringPath -Raw | ConvertFrom-Json
    if ($keyring.schemaVersion -ne 1 -or -not $keyring.keys -or $keyring.keys.Count -lt 1) {
        throw "Invalid owner commissioning trust keyring"
    }
    $keyIds = @{}
    $activeKeys = 0
    foreach ($key in $keyring.keys) {
        $validKeyId = $key.keyId -match "^[a-zA-Z0-9][a-zA-Z0-9._-]{2,63}$"
        $validPublicKey = -not [string]::IsNullOrWhiteSpace($key.publicKeyPem) -and
            $key.publicKeyPem -match "-----BEGIN PUBLIC KEY-----"
        $validStatus = @("active", "revoked") -contains $key.status
        if (-not $validKeyId -or -not $validPublicKey -or -not $validStatus -or $keyIds.ContainsKey($key.keyId)) {
            throw "Invalid owner commissioning trust key entry"
        }
        $keyIds[$key.keyId] = $true
        if ($key.status -eq "active") { $activeKeys++ }
    }
    if ($activeKeys -lt 1) {
        throw "Production trust keyring requires at least one active key"
    }
    $trustRelativePath = "payload/manufacturer-owner-trust.json"
    Copy-Item -LiteralPath $keyringPath -Destination (Join-Path $staging $trustRelativePath)
    $ownerTrustArtifact = [ordered]@{
        id = "owner-commissioning-trust"
        version = "1"
        relativePath = $trustRelativePath
        redistributionEvidence = "BIO-EMS-MANUFACTURER-PUBLIC-KEYS"
    }
}
elseif (-not [string]::IsNullOrWhiteSpace($OwnerTrustKeyring)) {
    throw "Pilot staging must not embed the Production owner trust keyring"
}

function Invoke-Npm([string]$WorkingDirectory, [string[]]$Arguments) {
    & npm @Arguments --prefix $WorkingDirectory
    if ($LASTEXITCODE -ne 0) { throw "npm command failed" }
}

function New-DeterministicZip([string]$SourceDirectory, [string]$DestinationFile) {
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $stream = [System.IO.File]::Open($DestinationFile, [System.IO.FileMode]::CreateNew)
    try {
        $archive = New-Object System.IO.Compression.ZipArchive(
            $stream,
            [System.IO.Compression.ZipArchiveMode]::Create,
            $false
        )
        try {
            $source = [System.IO.Path]::GetFullPath($SourceDirectory)
            Get-ChildItem -LiteralPath $source -File -Recurse |
                Sort-Object FullName |
                ForEach-Object {
                    $relative = $_.FullName.Substring($source.Length).TrimStart('\', '/') -replace '\\', '/'
                    $entry = $archive.CreateEntry($relative, [System.IO.Compression.CompressionLevel]::Optimal)
                    $entry.LastWriteTime = $fixedTimestamp
                    $inputStream = $_.OpenRead()
                    $outputStream = $entry.Open()
                    try { $inputStream.CopyTo($outputStream) }
                    finally { $outputStream.Dispose(); $inputStream.Dispose() }
                }
        }
        finally { $archive.Dispose() }
    }
    finally { $stream.Dispose() }
}

Invoke-Npm (Join-Path $repository "backend") @("ci")
Invoke-Npm (Join-Path $repository "backend") @("run", "build")
$adminRecoveryTrustArtifact = $null
if (-not [string]::IsNullOrWhiteSpace($AdminRecoveryTrustKeyring)) {
    $trustRelativePath = "payload/manufacturer-admin-recovery-trust.json"
    & node (Join-Path $repository "backend\dist\src\scripts\stage-admin-recovery-trust.js") `
        ([IO.Path]::GetFullPath($AdminRecoveryTrustKeyring)) (Join-Path $staging $trustRelativePath)
    if ($LASTEXITCODE -ne 0) { throw "Company ADMIN recovery public trust was rejected" }
    $adminRecoveryTrustArtifact = [ordered]@{
        id = "admin-recovery-trust"
        version = "1"
        relativePath = $trustRelativePath
        redistributionEvidence = "BIO-EMS-MANUFACTURER-PUBLIC-KEYS"
    }
}
elseif ($ReleaseChannel -eq "Production") {
    throw "Production staging requires company ADMIN recovery public trust"
}
Invoke-Npm (Join-Path $repository "frontend") @("ci")
$env:VITE_API_BASE_URL = "https://localhost/api/v1"
Invoke-Npm (Join-Path $repository "frontend") @("run", "build")

$backendStage = Join-Path $staging "work\backend"
New-Item -ItemType Directory -Path $backendStage -Force | Out-Null
Copy-Item (Join-Path $repository "backend\dist") $backendStage -Recurse
Copy-Item (Join-Path $repository "backend\package.json") $backendStage
Copy-Item (Join-Path $repository "backend\package-lock.json") $backendStage
Invoke-Npm $backendStage @("ci", "--omit=dev")
$bridgeBuild = Join-Path $repository "tools\bluetooth-bridge\dist\BIOEMS-Bluetooth-Bridge"
if (-not (Test-Path (Join-Path $bridgeBuild "BIOEMS-Bluetooth-Bridge.exe") -PathType Leaf)) {
    throw "Bluetooth relay executable is missing; build tools/bluetooth-bridge before staging"
}
Copy-Item -LiteralPath $bridgeBuild -Destination (Join-Path $backendStage "bluetooth-bridge") -Recurse

$frontendStage = Join-Path $staging "work\frontend"
Copy-Item (Join-Path $repository "frontend\dist") $frontendStage -Recurse
New-DeterministicZip $backendStage (Join-Path $staging "payload\backend.zip")
New-DeterministicZip $frontendStage (Join-Path $staging "payload\frontend.zip")
New-DeterministicZip $firmwarePackage (Join-Path $staging "payload\firmware-site-controller.zip")
# Keep release provenance metadata out of the installed provisioner payload.
$simPayload = Join-Path $staging "work\sim-firmware"
New-Item -ItemType Directory -Path $simPayload -Force | Out-Null
Copy-Item -LiteralPath $simManifestPath,$simHex -Destination $simPayload
New-DeterministicZip $simPayload (Join-Path $staging "payload\firmware-sim-d4-nano.zip")

$lock = Get-Content (Join-Path $scriptRoot "vendor-input-lock.json") -Raw | ConvertFrom-Json
$artifacts = @(
    [ordered]@{ id = "backend"; version = (Get-Content (Join-Path $repository "VERSION") -Raw).Trim(); relativePath = "payload/backend.zip"; redistributionEvidence = "PROPRIETARY-BIO-EMS" },
    [ordered]@{ id = "frontend"; version = (Get-Content (Join-Path $repository "VERSION") -Raw).Trim(); relativePath = "payload/frontend.zip"; redistributionEvidence = "PROPRIETARY-BIO-EMS" },
    [ordered]@{ id = "site-controller-firmware"; version = $firmwareManifest.firmwareVersion; relativePath = "payload/firmware-site-controller.zip"; redistributionEvidence = "PROPRIETARY-BIO-EMS" },
    [ordered]@{ id = "sim-d4-firmware"; version = $simManifest.firmwareVersion; relativePath = "payload/firmware-sim-d4-nano.zip"; redistributionEvidence = "PROPRIETARY-BIO-EMS" }
)
if ($null -ne $ownerTrustArtifact) {
    $artifacts += $ownerTrustArtifact
}
if ($null -ne $adminRecoveryTrustArtifact) {
    $artifacts += $adminRecoveryTrustArtifact
}
foreach ($input in $lock.inputs) {
    $source = Join-Path $vendor $input.fileName
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) { throw "Missing vendor input: $($input.id)" }
    $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $source).Hash.ToLowerInvariant()
    if ($actual -ne $input.sha256) { throw "Vendor input checksum mismatch: $($input.id)" }
    $relative = "payload/$($input.fileName)"
    Copy-Item -LiteralPath $source -Destination (Join-Path $staging $relative)
    $artifacts += [ordered]@{ id = $input.id; version = $input.version; relativePath = $relative; redistributionEvidence = $input.licenseEvidenceUrl }
}
foreach ($artifact in $artifacts) {
    $artifact.sha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $staging $artifact.relativePath)).Hash.ToLowerInvariant()
}

$manifest = [ordered]@{
    schemaVersion = 1
    product = "BIO-EMS"
    productVersion = (Get-Content (Join-Path $repository "VERSION") -Raw).Trim()
    architecture = "x64"
    releaseChannel = $ReleaseChannel
    installerTechnology = "Inno Setup 6"
    generatedAt = $BuildTimestamp
    sourceCommit = $SourceCommit
    artifacts = $artifacts
}
$manifestJson = $manifest | ConvertTo-Json -Depth 8
$utf8WithoutBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText(
    (Join-Path $staging "package-manifest.json"),
    $manifestJson,
    $utf8WithoutBom
)
Remove-Item -LiteralPath (Join-Path $staging "work") -Recurse -Force

$env:BIOEMS_INSTALLER_STAGING_DIR = $staging
Invoke-Npm (Join-Path $repository "backend") @("run", "validate:windows-installer")
Write-Host "BIO-EMS deterministic staging: PASS"
