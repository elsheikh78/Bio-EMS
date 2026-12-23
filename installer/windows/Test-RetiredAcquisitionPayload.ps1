$ErrorActionPreference = 'Stop'
$parseTokens = $null
$parseErrors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile(
    (Join-Path $PSScriptRoot 'Invoke-DEP0105Lifecycle.ps1'), [ref]$parseTokens, [ref]$parseErrors
)
if ($parseErrors.Count) { throw ($parseErrors | Out-String) }
foreach ($name in @('Get-CheckedRetirementItem', 'Get-RetirementFiles', 'Remove-RetiredAcquisitionPayload')) {
    $node = $ast.Find({
        param($candidate)
        $candidate -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $candidate.Name -eq $name
    }, $true)
    if (-not $node) { throw "Missing retirement function $name" }
    . ([scriptblock]::Create($node.Extent.Text))
}
$root = Join-Path $env:RUNNER_TEMP ('bioems-retire-test-' + [guid]::NewGuid().ToString('N'))
$app = New-Item -ItemType Directory -Path (Join-Path $root 'application') -Force
$backup = New-Item -ItemType Directory -Path (Join-Path $root 'backup') -Force
$relative = 'runtime\avrdude\old.txt'
$current = Join-Path $app.FullName $relative
$copy = Join-Path $backup.FullName ('application\' + $relative)
$manifest = Join-Path $backup.FullName 'backup-manifest.json'
New-Item -ItemType Directory -Path (Split-Path -Parent $current), (Split-Path -Parent $copy) -Force | Out-Null
Set-Content -LiteralPath $current -Value 'retired tool'
Set-Content -LiteralPath $copy -Value 'tampered copy'
$entry = [ordered]@{ relativePath = $relative; sha256 = (Get-FileHash -LiteralPath $current -Algorithm SHA256).Hash.ToLowerInvariant() }
@{ schemaVersion = 1; application = @($entry) } | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $manifest -Encoding UTF8
try {
    $rejected = $false
    try { Remove-RetiredAcquisitionPayload $app.FullName $backup.FullName } catch { $rejected = $_.Exception.Message -match 'byte-for-byte' }
    if (-not $rejected -or -not (Test-Path -LiteralPath $current)) { throw 'Corrupted rollback content did not stop retirement' }

    Copy-Item -LiteralPath $current -Destination $copy -Force
    $outside = New-Item -ItemType Directory -Path (Join-Path $root 'unrelated')
    $outsideSentinel = Join-Path $outside.FullName 'do-not-delete.txt'
    Set-Content -LiteralPath $outsideSentinel -Value 'retain'
    New-Item -ItemType Directory -Path (Join-Path $app.FullName 'firmware') | Out-Null
    $junction = New-Item -ItemType Junction -Path (Join-Path $app.FullName 'firmware\sim-d4-nano') -Target $outside.FullName
    $rejected = $false
    try { Remove-RetiredAcquisitionPayload $app.FullName $backup.FullName } catch { $rejected = $_.Exception.Message -match 'linked' }
    if (-not $rejected -or -not (Test-Path -LiteralPath $outsideSentinel) -or -not (Test-Path -LiteralPath $current)) {
        throw 'Linked path was followed or files were removed before all guards ran'
    }
    # Delete the junction itself without recursing into its target in Windows PS 5.1.
    [IO.Directory]::Delete($junction.FullName)

    $retired = @(Remove-RetiredAcquisitionPayload $app.FullName $backup.FullName)
    if ($retired.Count -ne 1 -or (Test-Path -LiteralPath $current) -or -not (Test-Path -LiteralPath $copy) -or
        -not (Test-Path -LiteralPath $outsideSentinel)) {
        throw 'Retirement did not preserve the verified snapshot and unrelated data'
    }
} finally {
    $linkPath = Join-Path $app.FullName 'firmware\sim-d4-nano'
    if (Test-Path -LiteralPath $linkPath) { [IO.Directory]::Delete($linkPath) }
    Remove-Item -LiteralPath $root -Recurse -Force
}
Write-Host 'Guarded retired payload: tamper, link rejection and rollback preservation PASS'
