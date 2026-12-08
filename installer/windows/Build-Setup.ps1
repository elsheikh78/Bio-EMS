[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RepositoryRoot,
    [Parameter(Mandatory = $true)]
    [string]$StagingDirectory,
    [Parameter(Mandatory = $true)]
    [string]$InnoCompiler,
    [Parameter(Mandatory = $true)]
    [string]$CompilerPackageEvidence,
    [Parameter(Mandatory = $true)]
    [string]$CommercialLicenseEvidence
)

$ErrorActionPreference = "Stop"
$repository = [System.IO.Path]::GetFullPath($RepositoryRoot)
$staging = [System.IO.Path]::GetFullPath($StagingDirectory)
$compiler = [System.IO.Path]::GetFullPath($InnoCompiler)
$compilerEvidencePath = [System.IO.Path]::GetFullPath($CompilerPackageEvidence)
$licenseEvidence = [System.IO.Path]::GetFullPath($CommercialLicenseEvidence)

foreach ($requiredFile in @(
    $compiler,
    $compilerEvidencePath,
    $licenseEvidence,
    (Join-Path $staging "package-manifest.json")
)) {
    if (-not (Test-Path -LiteralPath $requiredFile -PathType Leaf)) {
        throw "Required controlled build input is missing"
    }
}

$compilerEvidence = Get-Content -LiteralPath $compilerEvidencePath -Raw | ConvertFrom-Json
if ($compilerEvidence.version -ne "6.7.3" -or $compilerEvidence.sha256 -notmatch '^[a-f0-9]{64}$') {
    throw "Inno Setup compiler must have verified 6.7.3 package evidence"
}

$env:BIOEMS_INSTALLER_STAGING_DIR = $staging
& npm run validate:windows-installer --prefix (Join-Path $repository "backend")
if ($LASTEXITCODE -ne 0) { throw "Installer staging validation failed" }

$version = (Get-Content (Join-Path $repository "VERSION") -Raw).Trim()
$sourceCommit = (Get-Content -LiteralPath (Join-Path $staging "package-manifest.json") -Raw | ConvertFrom-Json).sourceCommit
if ($sourceCommit -notmatch '^[a-f0-9]{40}$') { throw "Staging source commit is invalid" }
if (("$version+$sourceCommit").Length -gt 50) { throw "Signed product version exceeds Inno Setup's 50-character resource limit" }
$source = Join-Path $repository "installer\windows\BioEMS.iss"
& $compiler "/Qp" "/DStageRoot=$staging" "/DProductVersion=$version" "/DSourceCommit=$sourceCommit" $source
if ($LASTEXITCODE -ne 0) { throw "Inno Setup compilation failed" }

$setupPath = Join-Path $staging "output\BIO-EMS-Setup-$version-x64.exe"
if (-not (Test-Path -LiteralPath $setupPath -PathType Leaf)) {
    throw "Expected Setup output is missing"
}

$evidence = [ordered]@{
    schemaVersion = 1
    productVersion = $version
    sourceCommit = $sourceCommit
    setupFile = [System.IO.Path]::GetFileName($setupPath)
    # This is intentionally the unsigned compiler output hash; the signing workflow records signedSetupSha256 after Authenticode signing.
    setupSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $setupPath).Hash.ToLowerInvariant()
    packageManifestSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $staging "package-manifest.json")).Hash.ToLowerInvariant()
    compiler = "Inno Setup 6.7.3"
    compilerPackageSha256 = $compilerEvidence.sha256
    commercialLicenseEvidenceSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $licenseEvidence).Hash.ToLowerInvariant()
    builtAt = (Get-Date).ToUniversalTime().ToString("o")
}
$json = $evidence | ConvertTo-Json -Depth 4
$utf8WithoutBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText(
    (Join-Path $staging "output\build-evidence.json"),
    $json,
    $utf8WithoutBom
)
Write-Host "BIO-EMS Setup build: PASS"
