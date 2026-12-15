[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$SetupPath)
$ErrorActionPreference='Stop'
$base='https://localhost/api/v1'
$application='C:\Program Files\BIO-EMS'
$persistent='C:\ProgramData\BIO-EMS'
$receipt=Join-Path $persistent 'licensing\installation-provisioning-receipt.json'
$identity=(Get-Content -LiteralPath $receipt -Raw | ConvertFrom-Json).installationId
$environmentPath=Join-Path $persistent 'config\backend.env'
$tokenBefore=@(Get-Content -LiteralPath $environmentPath | Where-Object { $_.StartsWith('BIOEMS_PROVISIONER_TOKEN=') })
if ($tokenBefore.Count -ne 1) {throw 'Expected one existing Provisioner secret'}
$login=Invoke-RestMethod -Uri "$base/auth/login" -Method Post -ContentType 'application/json' -Body (@{username='ci-admin';password='CiAdminPilot2026'} | ConvertTo-Json)
$headers=@{Authorization="Bearer $($login.access_token)"}
$installed=Invoke-RestMethod -Uri "$base/platform-updates" -Headers $headers
$manifest=Get-Content -LiteralPath (Join-Path $application 'manifest\package-manifest.json') -Raw | ConvertFrom-Json
if ($installed.installedVersion -ne $manifest.productVersion -or $installed.sourceCommit -ne $manifest.sourceCommit) {throw 'Installed update status does not match the package manifest'}
$cloudRejected=$false
try {Invoke-RestMethod -Uri "$base/platform-updates/internet" -Method Post -Headers $headers | Out-Null} catch {$cloudRejected=$_.Exception.Response -and [int]$_.Exception.Response.StatusCode -eq 503}
if (-not $cloudRejected) {throw 'Cloud updater must remain disabled'}
# Stream the installer instead of buffering a large EXE in Windows PowerShell's
# Invoke-RestMethod. Keep a bounded timeout for upload plus signature validation.
Add-Type -AssemblyName System.Net.Http
$http=New-Object System.Net.Http.HttpClient
$http.Timeout=[TimeSpan]::FromMinutes(10)
$http.DefaultRequestHeaders.Authorization=New-Object System.Net.Http.Headers.AuthenticationHeaderValue('Bearer',$login.access_token)
$inputStream=[IO.File]::OpenRead($SetupPath)
$content=New-Object System.Net.Http.StreamContent($inputStream)
$content.Headers.ContentType=New-Object System.Net.Http.Headers.MediaTypeHeaderValue('application/octet-stream')
$content.Headers.ContentLength=$inputStream.Length
Write-Host "Uploading signed client Setup ($($inputStream.Length) bytes)"
try {
  $response=$http.PostAsync("$base/platform-updates/upload",$content).GetAwaiter().GetResult()
  $responseText=$response.Content.ReadAsStringAsync().GetAwaiter().GetResult()
  if (-not $response.IsSuccessStatusCode) {throw "Update upload HTTP $([int]$response.StatusCode): $responseText"}
  $job=$responseText | ConvertFrom-Json
} catch {
  Get-ChildItem -LiteralPath (Join-Path $persistent 'update-jobs') -Filter '*.json' -ErrorAction SilentlyContinue | ForEach-Object {Get-Content -LiteralPath $_.FullName -Raw}
  Get-ChildItem -LiteralPath (Join-Path $persistent 'update-jobs') -Filter '*.exe' -ErrorAction SilentlyContinue | Select-Object Name,Length | Format-Table
  Get-Service BIOEMS-Backend -ErrorAction SilentlyContinue | Format-Table Name,Status
  throw
} finally {$content.Dispose();$inputStream.Dispose();$http.Dispose()}
if ($job.state -ne 'PREPARED' -or $job.sha256 -ne (Get-FileHash -Algorithm SHA256 -LiteralPath $SetupPath).Hash.ToLowerInvariant()) {throw 'Update package did not pass verification'}
# Stage the retired application payload left on disk by an older Setup. The
# update must retire only these verified paths and preserve actual site data.
$retiredMarkers = @(
    'firmware\sim-d4-nano\retirement-ci.txt',
    'runtime\avrdude\retirement-ci.txt',
    'backend\dist\src\modules\device-provisioning\sim-flashing.runner.js'
)
foreach ($relative in $retiredMarkers) {
    $candidate = Join-Path $application $relative
    New-Item -ItemType Directory -Path (Split-Path -Parent $candidate) -Force | Out-Null
    Set-Content -LiteralPath $candidate -Value 'retired CI payload' -Encoding ASCII
}
$unrelated = Join-Path $persistent 'data\retirement-kept-ci.txt'
Set-Content -LiteralPath $unrelated -Value 'preserve customer data' -Encoding ASCII
Invoke-RestMethod -Uri "$base/platform-updates/$($job.jobId)/apply" -Method Post -Headers $headers | Out-Null
$deadline=[DateTime]::UtcNow.AddMinutes(15)
$path=Join-Path $persistent "update-jobs\$($job.jobId).json"
do {
  Start-Sleep -Seconds 3
  try {$status=Get-Content -LiteralPath $path -Raw | ConvertFrom-Json} catch {continue}
  if ($status.state -in @('SUCCEEDED','FAILED')) {break}
} while ([DateTime]::UtcNow -lt $deadline)
if ($status.state -ne 'SUCCEEDED') {
  foreach ($diagnostic in @('post-update-failure.json','pending-lifecycle.json','last-lifecycle.json','post-install-health.json')) {
    Get-Content -LiteralPath (Join-Path $persistent "logs\$diagnostic") -Raw -ErrorAction SilentlyContinue
  }
  Get-Content -LiteralPath (Join-Path $persistent 'logs\platform-restore-worker.log') -Tail 80 -ErrorAction SilentlyContinue
  Get-Content -LiteralPath (Join-Path $persistent "update-jobs\$($job.jobId).install.log") -Tail 120 -ErrorAction SilentlyContinue
  throw "Client update round trip failed state=$($status.state) error=$($status.error)"
}
if ((Get-Content -LiteralPath $receipt -Raw | ConvertFrom-Json).installationId -ne $identity) {throw 'Update changed installation identity'}
$tokenAfter=@(Get-Content -LiteralPath $environmentPath | Where-Object { $_.StartsWith('BIOEMS_PROVISIONER_TOKEN=') })
if ($tokenAfter.Count -ne 1 -or $tokenAfter[0] -cne $tokenBefore[0]) {throw 'Repair changed the existing Provisioner secret'}
$health=Invoke-RestMethod -Uri "$base/health"
if ($health.status -ne 'UP') {throw 'Backend did not recover'}
$lifecycle = Get-Content -LiteralPath (Join-Path $persistent 'logs\last-lifecycle.json') -Raw | ConvertFrom-Json
if ($lifecycle.state -ne 'UPDATE_HEALTH_VERIFIED' -or @($lifecycle.retiredAcquisitionPayload).Count -ne 3) {
    throw 'Repair did not record the retired acquisition payload'
}
foreach ($relative in $retiredMarkers) {
    if (Test-Path -LiteralPath (Join-Path $application $relative)) {
        throw "Retired acquisition remains in the active install: $relative"
    }
    $preserved = Join-Path (Join-Path $lifecycle.backupPath 'application') $relative
    if ((Get-Content -LiteralPath $preserved -Raw).Trim() -ne 'retired CI payload') {
        throw "Rollback snapshot did not preserve retired acquisition: $relative"
    }
}
if ((Get-Content -LiteralPath $unrelated -Raw).Trim() -ne 'preserve customer data') {
    throw 'Repair changed unrelated persistent data'
}
[xml]$provisioner = Get-Content -LiteralPath (Join-Path $application 'services\BIOEMS-Provisioner.xml') -Raw
$provisionerCertificate = @($provisioner.service.env | Where-Object name -eq 'BIOEMS_PROVISIONER_TLS_CERT')
if ($provisionerCertificate.Count -ne 1 -or $provisionerCertificate[0].value -ne (Join-Path $persistent 'config\bioems-local.cer')) {
    throw 'Repair lost the public TLS certificate path used for Direct commissioning'
}
$state=Invoke-RestMethod -Uri "$base/platform-updates" -Headers $headers
if ($state.latestJob.state -ne 'SUCCEEDED' -or $state.internetEnabled) {throw 'Client cannot see terminal update result'}
# Modifying the signed executable must fail verification before installation.
$bad=Join-Path $env:RUNNER_TEMP 'tampered-bioems-update.exe'
Copy-Item -LiteralPath $SetupPath -Destination $bad
$stream=[IO.File]::Open($bad,[IO.FileMode]::Open,[IO.FileAccess]::ReadWrite)
try {$stream.Position=4096; $value=$stream.ReadByte(); $stream.Position=4096; $stream.WriteByte(($value -bxor 1))} finally {$stream.Dispose()}
$rejected=$false
try {& (Join-Path $application 'installer\Test-PlatformUpdatePackage.ps1') -PackagePath $bad | Out-Null} catch {$rejected=$true}
Remove-Item -LiteralPath $bad -Force
if (-not $rejected) {throw 'Tampered package was accepted'}
Write-Host 'BIO-EMS client update upload/verify/dispatch/Repair/health/result/tamper: PASS'
