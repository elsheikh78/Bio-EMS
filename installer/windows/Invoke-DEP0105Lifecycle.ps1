[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][ValidateSet("PreUpdate", "PostUpdate", "Uninstall", "NewInstallCleanup")][string]$Mode,
    [Parameter(Mandatory = $true)][string]$ApplicationRoot,
    [Parameter(Mandatory = $true)][string]$PersistentRoot,
    [switch]$PilotMode
)

$ErrorActionPreference = "Stop"
$application = [IO.Path]::GetFullPath($ApplicationRoot)
$persistent = [IO.Path]::GetFullPath($PersistentRoot)
$services = @("BIOEMS-RestoreWorker", "BIOEMS-Backend", "BIOEMS-Provisioner", "BIOEMS-InfluxDB", "BIOEMS-MQTT")
$pointer = Join-Path $persistent "logs\pending-lifecycle.json"

function Invoke-Robocopy([string]$source, [string]$destination) {
    New-Item -ItemType Directory -Path $destination -Force | Out-Null
    $copyOutput = & robocopy.exe $source $destination /MIR /XJ /R:2 /W:1 /NFL /NDL /NP 2>&1
    $copyExitCode = $LASTEXITCODE
    if ($copyExitCode -gt 7) {
        $detail = ($copyOutput | Out-String).Trim()
        throw "Controlled lifecycle copy failed: source=$source destination=$destination robocopyExitCode=$copyExitCode detail=$detail"
    }
}
function Stop-ControlledServices {
    foreach ($service in $services) {
        Stop-Service -Name $service -Force -ErrorAction SilentlyContinue
        $deadline = (Get-Date).AddSeconds(30)
        do {
            $current = Get-Service -Name $service -ErrorAction SilentlyContinue
            if (-not $current -or $current.Status -eq "Stopped") { break }
            Start-Sleep -Milliseconds 250
        } while ((Get-Date) -lt $deadline)
        if ($current -and $current.Status -ne "Stopped") {
            throw "BIO-EMS lifecycle could not quiesce service $service before snapshot"
        }
    }

    # Mosquitto persists mosquitto.db during shutdown. A service can report
    # Stopped before the child broker process has fully released its database
    # handle, especially on legacy installations. Do not snapshot until the
    # controlled runtime process has actually exited.
    $mqttRuntime = Join-Path $application "runtime\mosquitto"
    $processDeadline = (Get-Date).AddSeconds(30)
    do {
        $mqttProcesses = @(Get-Process -Name "mosquitto" -ErrorAction SilentlyContinue | Where-Object {
            try { $_.Path -and $_.Path.StartsWith($mqttRuntime, [StringComparison]::OrdinalIgnoreCase) } catch { $false }
        })
        if ($mqttProcesses.Count -eq 0) { break }
        Start-Sleep -Milliseconds 250
    } while ((Get-Date) -lt $processDeadline)
    if ($mqttProcesses.Count -gt 0) {
        throw "BIO-EMS lifecycle could not quiesce the controlled Mosquitto process before snapshot"
    }
}
function Grant-LifecycleAdministratorAccess([string]$path) {
    if (-not (Test-Path -LiteralPath $path -PathType Container)) {
        New-Item -ItemType Directory -Path $path -Force | Out-Null
    }
    & icacls.exe $path /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" /C /Q | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to prepare BIO-EMS lifecycle access for $path (icacls exit code $LASTEXITCODE)"
    }
}
function Grant-LifecycleFileReadAccess([string]$path) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { return }
    & takeown.exe /F $path /A | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to take ownership of legacy BIO-EMS lifecycle file $path (takeown exit code $LASTEXITCODE)"
    }
    & icacls.exe $path /grant:r "*S-1-5-18:F" "*S-1-5-32-544:F" /C /Q | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to grant lifecycle read access to legacy BIO-EMS file $path (icacls exit code $LASTEXITCODE)"
    }
}
function Grant-LifecycleTreeRestoreAccess([string]$path) {
    if (-not (Test-Path -LiteralPath $path -PathType Container)) { return }
    & takeown.exe /F $path /A /R /D Y | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to take ownership of verified BIO-EMS lifecycle backup $path (takeown exit code $LASTEXITCODE)"
    }
    & icacls.exe $path /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" /T /C /Q | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to grant restore access to verified BIO-EMS lifecycle backup $path (icacls exit code $LASTEXITCODE)"
    }
}
function Write-Utf8([string]$path, [object]$value) {
    [IO.File]::WriteAllText($path, ($value | ConvertTo-Json -Depth 8), (New-Object Text.UTF8Encoding($false)))
}
function Repair-InstallationProvisioningReceiptMetadata(
    [string]$identityPath,
    [string]$receiptPath
) {
    $repairScript = Join-Path $application "backend\dist\src\scripts\repair-installation-provisioning-receipt.js"
    if (-not (Test-Path -LiteralPath $repairScript -PathType Leaf)) {
        throw "Installation provisioning receipt repair command is missing"
    }

    $node = @(Get-ChildItem -LiteralPath (Join-Path $application "runtime\node") -Filter "node.exe" -File -Recurse)
    if ($node.Count -ne 1) { throw "Receipt repair expected exactly one controlled Node.js executable" }

    $previousSqlitePath = $env:BIOEMS_SQLITE_PATH
    $previousIdentityPath = $env:BIOEMS_INSTALLATION_IDENTITY_PATH
    $previousReceiptPath = $env:BIOEMS_INSTALLATION_PROVISIONING_RECEIPT_PATH
    try {
        $env:BIOEMS_SQLITE_PATH = Join-Path $persistent "data\bioems.db"
        $env:BIOEMS_INSTALLATION_IDENTITY_PATH = $identityPath
        $env:BIOEMS_INSTALLATION_PROVISIONING_RECEIPT_PATH = $receiptPath

        $repairOutput = @(& $node[0].FullName $repairScript 2>&1)
        $repairExitCode = $LASTEXITCODE
        if ($repairExitCode -ne 0) {
            $detail = ($repairOutput | Out-String).Trim()
            throw "Installation provisioning receipt metadata repair failed with exit code $repairExitCode detail=$detail"
        }
    }
    finally {
        if ($null -eq $previousSqlitePath) { Remove-Item Env:BIOEMS_SQLITE_PATH -ErrorAction SilentlyContinue }
        else { $env:BIOEMS_SQLITE_PATH = $previousSqlitePath }
        if ($null -eq $previousIdentityPath) { Remove-Item Env:BIOEMS_INSTALLATION_IDENTITY_PATH -ErrorAction SilentlyContinue }
        else { $env:BIOEMS_INSTALLATION_IDENTITY_PATH = $previousIdentityPath }
        if ($null -eq $previousReceiptPath) { Remove-Item Env:BIOEMS_INSTALLATION_PROVISIONING_RECEIPT_PATH -ErrorAction SilentlyContinue }
        else { $env:BIOEMS_INSTALLATION_PROVISIONING_RECEIPT_PATH = $previousReceiptPath }
    }
}
function Repair-BackendIdentityProvisioning {
    $licensing = Join-Path $persistent "licensing"
    $identityPath = Join-Path $licensing "installation-identity.json"
    $receiptPath = Join-Path $licensing "installation-provisioning-receipt.json"
    $identityExists = Test-Path -LiteralPath $identityPath -PathType Leaf
    $receiptExists = Test-Path -LiteralPath $receiptPath -PathType Leaf

    if ($identityExists -xor $receiptExists) {
        throw "Incomplete installation identity state; Repair will not replace partial identity evidence"
    }
    if ($identityExists) {
        Grant-LifecycleAdministratorAccess $licensing
        Repair-InstallationProvisioningReceiptMetadata $identityPath $receiptPath
        return
    }

    Grant-LifecycleAdministratorAccess $licensing
    & icacls.exe $licensing /inheritance:r /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" "NT SERVICE\BIOEMS-Backend:(OI)(CI)M" /C /Q | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Unable to prepare licensing ACL for legacy identity provisioning" }

    $xmlPath = Join-Path $application "services\BIOEMS-Backend.xml"
    if (-not (Test-Path -LiteralPath $xmlPath -PathType Leaf)) {
        throw "BIOEMS-Backend service definition is missing during Repair"
    }
    & takeown.exe /F $xmlPath /A | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Unable to take ownership of the Backend service definition during Repair" }
    & icacls.exe $xmlPath /grant:r "*S-1-5-18:F" "*S-1-5-32-544:F" /C /Q | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Unable to update the Backend service definition during Repair" }

    [xml]$definition = Get-Content -LiteralPath $xmlPath -Raw
    $definition.service.executable = "powershell.exe"
    $launcher = Join-Path $application "installer\Invoke-BackendPreStart.ps1"
    $node = @(Get-ChildItem -LiteralPath (Join-Path $application "runtime\node") -Filter "node.exe" -File -Recurse)
    if ($node.Count -ne 1) { throw "Repair expected exactly one controlled Node.js executable" }
    $provisioner = Join-Path $application "backend\dist\src\scripts\provision-installation-identity.js"
    $backend = Join-Path $application "backend\dist\src\scripts\start-windows-service.js"
    $diagnostic = Join-Path $persistent "logs\lic11-prestart.log"
    $definition.service.arguments = "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$launcher`" -NodeExecutable `"$($node[0].FullName)`" -ProvisioningScript `"$provisioner`" -IdentityPath `"$identityPath`" -ReceiptPath `"$receiptPath`" -DiagnosticLogPath `"$diagnostic`" -BackendScript `"$backend`""

    foreach ($name in @("BIOEMS_INSTALLATION_IDENTITY_PATH", "BIOEMS_INSTALLATION_PROVISIONING_RECEIPT_PATH", "BIOEMS_PILOT_MODE")) {
        @($definition.service.env | Where-Object { $_.name -eq $name }) | ForEach-Object {
            [void]$definition.service.RemoveChild($_)
        }
    }
    $environment = [ordered]@{
        BIOEMS_INSTALLATION_IDENTITY_PATH = $identityPath
        BIOEMS_INSTALLATION_PROVISIONING_RECEIPT_PATH = $receiptPath
    }
    if ($PilotMode) { $environment.BIOEMS_PILOT_MODE = "true" }
    foreach ($entry in $environment.GetEnumerator()) {
        $nodeElement = $definition.CreateElement("env")
        $nodeElement.SetAttribute("name", $entry.Key)
        $nodeElement.SetAttribute("value", $entry.Value)
        [void]$definition.service.AppendChild($nodeElement)
    }

    $settings = New-Object Xml.XmlWriterSettings
    $settings.Indent = $true
    $settings.Encoding = New-Object Text.UTF8Encoding($false)
    $writer = [Xml.XmlWriter]::Create($xmlPath, $settings)
    try { $definition.Save($writer) } finally { $writer.Dispose() }
}
function Remove-DeviceProvisionerWhenAbsentFromSnapshot([string]$snapshotRoot) {
    $snapshotWrapper = Join-Path $snapshotRoot "application\services\BIOEMS-Provisioner.exe"
    if (Test-Path -LiteralPath $snapshotWrapper -PathType Leaf) { return }
    Stop-Service -Name "BIOEMS-Provisioner" -Force -ErrorAction SilentlyContinue
    if (Get-Service -Name "BIOEMS-Provisioner" -ErrorAction SilentlyContinue) {
        & sc.exe delete "BIOEMS-Provisioner" | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Unable to remove Device Provisioner introduced by failed update" }
    }
}
function New-DeviceProvisionerToken {
    $bytes = New-Object byte[] 32
    $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
    try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
    return ([BitConverter]::ToString($bytes) -replace "-", "").ToLowerInvariant()
}
function Test-ControlledProvisionerToken {
    param([string]$Token)
    # Fresh installers generate Base64; legacy Repair generates hexadecimal.
    # Preserve either existing secret instead of rotating one side of the link.
    if (-not $Token -or $Token.Length -lt 32) { return $false }
    if ($Token -cmatch '^[a-f0-9]+\z') { return $true }
    if ($Token -cnotmatch '^[A-Za-z0-9+/]+={0,2}\z') { return $false }
    try {
        $decoded = [Convert]::FromBase64String($Token)
        return [Convert]::ToBase64String($decoded) -ceq $Token
    } catch { return $false }
}
function Get-BackendEnvironmentValue([string]$path, [string]$name) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { return $null }
    $prefix = "$name="
    foreach ($line in [IO.File]::ReadAllLines($path)) {
        if ($line.StartsWith($prefix, [StringComparison]::Ordinal)) {
            return $line.Substring($prefix.Length)
        }
    }
    return $null
}
function Ensure-BackendEnvironmentValue([string]$path, [string]$name, [string]$value) {
    $current = Get-BackendEnvironmentValue $path $name
    if ($null -ne $current) {
        if ($current -ne $value) { throw "Existing $name conflicts with the controlled Device Provisioner value" }
        return
    }
    [IO.File]::AppendAllText($path, "`r`n$name=$value", (New-Object Text.UTF8Encoding($false)))
}
function Ensure-DeviceProvisionerService {
    $servicesRoot = Join-Path $application "services"
    $configRoot = Join-Path $persistent "config"
    $backendEnv = Join-Path $configRoot "backend.env"
    Grant-LifecycleAdministratorAccess $servicesRoot
    Grant-LifecycleAdministratorAccess $configRoot
    if (-not (Test-Path -LiteralPath $backendEnv -PathType Leaf)) {
        throw "Backend environment file is missing during Device Provisioner repair"
    }
    Grant-LifecycleFileReadAccess $backendEnv

    $provisionerUrl = "http://127.0.0.1:9444"
    $existingUrl = Get-BackendEnvironmentValue $backendEnv "BIOEMS_PROVISIONER_URL"
    if ($existingUrl -and $existingUrl -ne $provisionerUrl) {
        throw "Existing Device Provisioner URL is not the controlled loopback endpoint"
    }
    if (-not $existingUrl) {
        [IO.File]::AppendAllText($backendEnv, "`r`nBIOEMS_PROVISIONER_URL=$provisionerUrl", (New-Object Text.UTF8Encoding($false)))
    }

    $token = Get-BackendEnvironmentValue $backendEnv "BIOEMS_PROVISIONER_TOKEN"
    if (-not $token) {
        $token = New-DeviceProvisionerToken
        [IO.File]::AppendAllText($backendEnv, "`r`nBIOEMS_PROVISIONER_TOKEN=$token", (New-Object Text.UTF8Encoding($false)))
    }
    if (-not (Test-ControlledProvisionerToken $token)) {
        throw "Existing Device Provisioner token does not satisfy the controlled contract"
    }

    $wrapper = Join-Path $servicesRoot "BIOEMS-Provisioner.exe"
    $definitionPath = Join-Path $servicesRoot "BIOEMS-Provisioner.xml"
    $wrapperSources = @(Get-ChildItem -LiteralPath (Join-Path $application "runtime\service-wrapper") -Filter "WinSW-x64.exe" -File -Recurse)
    if ($wrapperSources.Count -ne 1) { throw "Repair expected exactly one controlled WinSW executable for Device Provisioner" }
    Copy-Item -LiteralPath $wrapperSources[0].FullName -Destination $wrapper -Force

    $node = @(Get-ChildItem -LiteralPath (Join-Path $application "runtime\node") -Filter "node.exe" -File -Recurse)
    if ($node.Count -ne 1) { throw "Repair expected exactly one controlled Node.js executable for Device Provisioner" }
    $esptools = @(Get-ChildItem -LiteralPath (Join-Path $application "runtime\esptool") -Filter "esptool.exe" -File -Recurse)
    if ($esptools.Count -ne 1) { throw "Repair expected exactly one controlled esptool executable" }
    $firmwareManifest = Join-Path $application "firmware\site-controller\manifest.json"
    if (-not (Test-Path -LiteralPath $firmwareManifest -PathType Leaf)) { throw "Governed ESP32-S3 firmware manifest is missing during Repair" }
    $publicCertificate = Join-Path $persistent "config\bioems-local.cer"
    if (-not (Test-Path -LiteralPath $publicCertificate -PathType Leaf)) { throw "The local TLS certificate required by Device Provisioner is missing during Repair" }
    $provisionerScript = Join-Path $application "backend\dist\src\scripts\start-device-provisioner.js"
    if (-not (Test-Path -LiteralPath $provisionerScript -PathType Leaf)) { throw "Device Provisioner service script is missing during Repair" }

    $settings = New-Object Xml.XmlWriterSettings
    $settings.Indent = $true
    $settings.OmitXmlDeclaration = $true
    $builder = New-Object Text.StringBuilder
    $writer = [Xml.XmlWriter]::Create($builder, $settings)
    $writer.WriteStartElement("service")
    foreach ($entry in @(
        @("id", "BIOEMS-Provisioner"), @("name", "BIOEMS-Provisioner"),
        @("description", "BIO-EMS controlled ESP32-S3 device provisioner"),
        @("executable", $node[0].FullName), @("arguments", "`"$provisionerScript`""),
        @("startmode", "Automatic"), @("delayedAutoStart", "true"),
        @("stoptimeout", "30 sec"), @("logpath", (Join-Path $persistent "logs\provisioner-service"))
    )) { $writer.WriteElementString($entry[0], $entry[1]) }
    foreach ($entry in ([ordered]@{
        BIOEMS_PROVISIONER_TOKEN = $token
        BIOEMS_APPLICATION_ROOT = $application
        BIOEMS_PROVISIONER_ESPTOOL_PATH = $esptools[0].FullName
        BIOEMS_PROVISIONER_FIRMWARE_MANIFEST = $firmwareManifest
        BIOEMS_PROVISIONER_TLS_CERT = $publicCertificate
        BIOEMS_PROVISIONER_PORT = "9444"
    }).GetEnumerator()) {
        $writer.WriteStartElement("env")
        $writer.WriteAttributeString("name", $entry.Key)
        $writer.WriteAttributeString("value", $entry.Value)
        $writer.WriteEndElement()
    }
    $writer.WriteStartElement("log"); $writer.WriteAttributeString("mode", "roll"); $writer.WriteEndElement()
    $writer.WriteStartElement("onfailure"); $writer.WriteAttributeString("action", "restart"); $writer.WriteAttributeString("delay", "10 sec"); $writer.WriteEndElement()
    $writer.WriteEndElement(); $writer.Dispose()
    [IO.File]::WriteAllText($definitionPath, $builder.ToString(), (New-Object Text.UTF8Encoding($false)))

    if (-not (Get-Service -Name "BIOEMS-Provisioner" -ErrorAction SilentlyContinue)) {
        & $wrapper install
        if ($LASTEXITCODE -ne 0) { throw "Device Provisioner service installation failed during Repair" }
    }
    & sc.exe config "BIOEMS-Provisioner" obj= "LocalSystem" start= "delayed-auto" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Device Provisioner service configuration failed during Repair" }
}
function Initialize-ControlledUpdateJobs {
    param([string]$PersistentRoot)
    $updateJobs = Join-Path $PersistentRoot "update-jobs"
    New-Item -ItemType Directory -Path $updateJobs -Force | Out-Null
    & icacls.exe $updateJobs /inheritance:r /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" "NT SERVICE\BIOEMS-Backend:(OI)(CI)M" /C /Q | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Unable to protect the controlled update job directory during Repair" }
}
function Ensure-RestoreWorkerService {
    Initialize-ControlledUpdateJobs $persistent
    $servicesRoot = Join-Path $application "services"
    Grant-LifecycleAdministratorAccess $servicesRoot
    $wrapper = Join-Path $servicesRoot "BIOEMS-RestoreWorker.exe"
    $definitionPath = Join-Path $servicesRoot "BIOEMS-RestoreWorker.xml"
    $wrapperSources = @(Get-ChildItem -LiteralPath (Join-Path $application "runtime\service-wrapper") -Filter "WinSW-x64.exe" -File -Recurse)
    if ($wrapperSources.Count -ne 1) { throw "Repair expected exactly one controlled WinSW executable" }
    Copy-Item -LiteralPath $wrapperSources[0].FullName -Destination $wrapper -Force

    $coordinator = Join-Path $application "installer\Invoke-PlatformRestoreCoordinator.ps1"
    if (-not (Test-Path -LiteralPath $coordinator -PathType Leaf)) { throw "Platform restore coordinator is missing during Repair" }
    $arguments = "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$coordinator`" -ApplicationRoot `"$application`" -PersistentRoot `"$persistent`""
    $settings = New-Object Xml.XmlWriterSettings
    $settings.Indent = $true
    $settings.OmitXmlDeclaration = $true
    $builder = New-Object Text.StringBuilder
    $writer = [Xml.XmlWriter]::Create($builder, $settings)
    $writer.WriteStartElement("service")
    foreach ($entry in @(
        @("id", "BIOEMS-RestoreWorker"), @("name", "BIOEMS-RestoreWorker"),
        @("description", "BIO-EMS privileged restore coordinator"), @("executable", "powershell.exe"),
        @("arguments", $arguments), @("startmode", "Automatic"), @("delayedAutoStart", "true"),
        @("stoptimeout", "30 sec"), @("logpath", (Join-Path $persistent "logs\restore-worker-service"))
    )) { $writer.WriteElementString($entry[0], $entry[1]) }
    $writer.WriteStartElement("log"); $writer.WriteAttributeString("mode", "roll"); $writer.WriteEndElement()
    $writer.WriteStartElement("onfailure"); $writer.WriteAttributeString("action", "restart"); $writer.WriteAttributeString("delay", "10 sec"); $writer.WriteEndElement()
    $writer.WriteEndElement(); $writer.Dispose()
    [IO.File]::WriteAllText($definitionPath, $builder.ToString(), (New-Object Text.UTF8Encoding($false)))

    if (-not (Get-Service -Name "BIOEMS-RestoreWorker" -ErrorAction SilentlyContinue)) {
        & $wrapper install
        if ($LASTEXITCODE -ne 0) { throw "Restore worker service installation failed during Repair" }
    }
    & sc.exe config "BIOEMS-RestoreWorker" obj= "LocalSystem" start= "delayed-auto" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Restore worker service configuration failed during Repair" }
}
function Get-Manifest([string]$root) {
    return @(Get-ChildItem -LiteralPath $root -File -Recurse | Sort-Object FullName | ForEach-Object {
        [ordered]@{ relativePath = $_.FullName.Substring($root.Length).TrimStart('\'); sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant() }
    })
}
function Get-CheckedRetirementItem([string]$root, [string]$relative) {
    $current = Get-Item -LiteralPath $root -Force
    if (-not $current.PSIsContainer -or ($current.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unsafe retirement root: $root"
    }
    foreach ($part in $relative.Split('\')) {
        if ($part -notmatch '^[a-zA-Z0-9_.-]+$' -or $part -in @('.', '..')) {
            throw "Invalid retirement path: $relative"
        }
        if (-not $current.PSIsContainer) { throw "Invalid retirement parent: $($current.FullName)" }
        $parent = $current.FullName
        $current = Get-ChildItem -LiteralPath $parent -Force | Where-Object Name -eq $part
        if (-not $current) { return $null }
        if ($current.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Retirement refuses a linked file or directory: $($current.FullName)"
        }
    }
    return $current
}
function Get-RetirementFiles([System.IO.FileSystemInfo]$item) {
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "Retirement refuses a linked file or directory: $($item.FullName)"
    }
    if (-not $item.PSIsContainer) { return $item }
    foreach ($child in (Get-ChildItem -LiteralPath $item.FullName -Force)) {
        Get-RetirementFiles $child
    }
}
function Remove-RetiredAcquisitionPayload([string]$applicationRoot, [string]$backupRoot) {
    $backupApp = Join-Path $backupRoot "application"
    $manifestPath = Join-Path $backupRoot "backup-manifest.json"
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    if ($manifest.schemaVersion -ne 1) { throw "Retirement requires a verified pre-update manifest" }

    $hashes = @{}
    foreach ($entry in $manifest.application) { $hashes[$entry.relativePath] = $entry.sha256 }

    $paths = @(
        "firmware\sim-d4-nano",
        "runtime\avrdude",
        "backend\dist\src\modules\device-provisioning\sim-flashing.runner.js",
        "backend\dist\src\modules\device-provisioning\sim-flashing.runner.js.map",
        "backend\dist\src\modules\device-provisioning\sim-flashing.runner.d.ts",
        "backend\dist\src\modules\device-provisioning\sim-flashing.runner.d.ts.map"
    )
    $normalizedApp = (Get-Item -LiteralPath $applicationRoot -Force).FullName.TrimEnd('\')
    $confirmed = @()
    foreach ($relative in $paths) {
        $item = Get-CheckedRetirementItem $applicationRoot $relative
        if (-not $item) { continue }
        $backupItem = Get-CheckedRetirementItem $backupApp $relative
        if (-not $backupItem -or $item.PSIsContainer -ne $backupItem.PSIsContainer) {
            throw "Retired payload is not present in the verified backup: $relative"
        }
        # Check both trees for links, then compare the live payload, the retained
        # rollback snapshot and its recorded hashes before deleting anything.
        $liveFiles = @(Get-RetirementFiles $item)
        $backupFiles = @(Get-RetirementFiles $backupItem)
        if ($liveFiles.Count -ne $backupFiles.Count) {
            throw "Retired payload and its snapshot differ: $relative"
        }
        foreach ($file in $liveFiles) {
            $path = $file.FullName.Substring($normalizedApp.Length).TrimStart('\')
            $snapshot = Get-CheckedRetirementItem $backupApp $path
            $recorded = $hashes[$path]
            if (-not $snapshot -or $snapshot.PSIsContainer -or $recorded -notmatch '^[0-9a-f]{64}$' -or
                (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash -ne $recorded -or
                (Get-FileHash -LiteralPath $snapshot.FullName -Algorithm SHA256).Hash -ne $recorded) {
                throw "Retired payload was not backed up byte-for-byte: $path"
            }
        }
        $confirmed += $relative
    }

    foreach ($relative in $confirmed) {
        $item = Get-CheckedRetirementItem $applicationRoot $relative
        if (-not $item) { continue }
        $null = @(Get-RetirementFiles $item)
        if ($item.PSIsContainer) {
            Remove-Item -LiteralPath $item.FullName -Recurse -Force
        } else {
            Remove-Item -LiteralPath $item.FullName -Force
        }
        if (Get-CheckedRetirementItem $applicationRoot $relative) {
            throw "Retired payload could not be removed: $relative"
        }
    }
    return $confirmed
}
function Remove-ControlledService([string]$service) {
    $wrapper = Join-Path $application "services\$service.exe"
    if (Test-Path -LiteralPath $wrapper -PathType Leaf) {
        # WinSW can return before the Service Control Manager has fully released
        # the service record. Treat the wrapper as the preferred uninstall path,
        # then verify/remove by the controlled service name below.
        & $wrapper uninstall 2>$null | Out-Null
    }

    $deadline = (Get-Date).AddSeconds(45)
    do {
        $current = Get-Service -Name $service -ErrorAction SilentlyContinue
        if (-not $current) { return }

        if ($current.Status -ne "Stopped") {
            Stop-Service -Name $service -Force -ErrorAction SilentlyContinue
        }

        & sc.exe delete $service 2>$null | Out-Null
        $deleteExitCode = $LASTEXITCODE
        # 0 = delete accepted, 1060 = already absent, 1072 = already marked
        # for deletion. The latter is expected while SCM releases handles.
        if ($deleteExitCode -notin @(0, 1060, 1072)) {
            throw "New Install cleanup could not request removal of controlled service $service (sc.exe exit code $deleteExitCode)"
        }
        Start-Sleep -Milliseconds 500
    } while ((Get-Date) -lt $deadline)

    if (Get-Service -Name $service -ErrorAction SilentlyContinue) {
        throw "New Install cleanup timed out waiting for controlled service $service to be removed"
    }
}

if ($Mode -eq "NewInstallCleanup") {
    # Destructive cleanup is deliberately a separate, explicit mode. Never infer it
    # from the presence of an old installation. Keep the complete cleanup inside
    # one diagnostic boundary so every failure named by Setup produces the log
    # that Setup tells the operator to inspect.
    $cleanupDiagnostic = Join-Path $env:WINDIR "Temp\BIO-EMS-NewInstallCleanup.log"
    Remove-Item -LiteralPath $cleanupDiagnostic -Force -ErrorAction SilentlyContinue
    try {
        $ownedPersistent = [IO.Path]::GetFullPath($persistent)
        $expectedPersistent = [IO.Path]::GetFullPath((Join-Path $env:ProgramData "BIO-EMS"))
        if (-not $ownedPersistent.Equals($expectedPersistent, [StringComparison]::OrdinalIgnoreCase)) {
            throw "New Install cleanup refuses a persistent root that is not the BIO-EMS ProgramData root"
        }

        Stop-ControlledServices
        foreach ($service in $services) {
            Remove-ControlledService $service
        }

        # Legacy September Pilot installs can protect BIO-EMS ProgramData with
        # service-owned explicit ACLs. New Install is already an explicitly
        # destructive operation, so reclaim only the BIO-EMS persistent tree
        # before reading certificate evidence or attempting recursive removal.
        if (Test-Path -LiteralPath $persistent -PathType Container) {
            & takeown.exe /F $persistent /A /R /D Y | Out-Null
            if ($LASTEXITCODE -ne 0) {
                throw "Unable to take ownership of legacy BIO-EMS ProgramData during New Install cleanup (takeown exit code $LASTEXITCODE)"
            }
            & icacls.exe $persistent /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" /T /C /Q | Out-Null
            if ($LASTEXITCODE -ne 0) {
                throw "Unable to normalize legacy BIO-EMS ProgramData ACLs during New Install cleanup (icacls exit code $LASTEXITCODE)"
            }
        }

        Get-NetFirewallRule -DisplayName "BIO-EMS HTTPS" -ErrorAction SilentlyContinue |
            Remove-NetFirewallRule -ErrorAction SilentlyContinue

        $certificateEvidence = Join-Path $persistent "config\tls-certificate.json"
        if (Test-Path -LiteralPath $certificateEvidence -PathType Leaf) {
            & icacls.exe $certificateEvidence /grant "*S-1-5-32-544:(R)" /C /Q | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "Unable to read BIO-EMS TLS certificate evidence during New Install cleanup" }
            $thumbprint = (Get-Content -LiteralPath $certificateEvidence -Raw | ConvertFrom-Json).thumbprint
            if ($thumbprint) {
                foreach ($store in @("Cert:\LocalMachine\My", "Cert:\LocalMachine\Root")) {
                    Get-ChildItem $store -ErrorAction SilentlyContinue |
                        Where-Object Thumbprint -eq $thumbprint |
                        Remove-Item -Force -ErrorAction SilentlyContinue
                }
            }
        }

        if (Test-Path -LiteralPath $persistent) {
            & takeown.exe /F $persistent /A /R /D Y | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "takeown failed with exit code $LASTEXITCODE" }

            & icacls.exe $persistent /inheritance:e /T /C /Q | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "ACL inheritance repair failed with exit code $LASTEXITCODE" }

            & icacls.exe $persistent /grant:r "*S-1-5-32-544:(OI)(CI)F" /T /C /Q | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "Administrator ACL repair failed with exit code $LASTEXITCODE" }

            Get-ChildItem -LiteralPath $persistent -Force -Recurse -ErrorAction SilentlyContinue |
                ForEach-Object { $_.Attributes = $_.Attributes -band (-bnot [IO.FileAttributes]::ReadOnly) }

            Remove-Item -LiteralPath $persistent -Recurse -Force
            if (Test-Path -LiteralPath $persistent) {
                throw "Persistent BIO-EMS directory still exists after controlled removal"
            }
        }

        Remove-Item -LiteralPath $cleanupDiagnostic -Force -ErrorAction SilentlyContinue
        Write-Host "BIO-EMS controlled New Install cleanup: PASS"
        exit 0
    } catch {
        $detail = "BIO-EMS New Install cleanup failed at $((Get-Date).ToUniversalTime().ToString('o')): $($_.Exception.Message)"
        [IO.File]::WriteAllText($cleanupDiagnostic, $detail, (New-Object Text.UTF8Encoding($false)))
        [Console]::Error.WriteLine("$detail Diagnostic: $cleanupDiagnostic")
        exit 41
    }
}

if ($Mode -eq "PreUpdate") {
    $diagnostic = Join-Path $env:TEMP "BIO-EMS-PreUpdate.log"
    $backup = $null
    try {
        # A previous update can leave a verified pointer behind when its
        # post-update health gate fails after restoring the previous snapshot.
        # Before starting another repair, deterministically restore and verify
        # that snapshot instead of deadlocking every future PreUpdate.
        if (Test-Path -LiteralPath $pointer -PathType Leaf) {
            $pendingState = Get-Content -LiteralPath $pointer -Raw | ConvertFrom-Json
            if ($pendingState.state -ne "VERIFIED_BACKUP_READY") {
                throw "Unsupported pending lifecycle state: $($pendingState.state)"
            }
            $pendingBackup = [IO.Path]::GetFullPath($pendingState.backupPath)
            $backupRootPath = [IO.Path]::GetFullPath((Join-Path $persistent "backups"))
            if (-not $pendingBackup.StartsWith($backupRootPath, [StringComparison]::OrdinalIgnoreCase) -or
                -not (Test-Path -LiteralPath (Join-Path $pendingBackup "backup-manifest.json") -PathType Leaf)) {
                throw "Pending lifecycle backup is invalid"
            }

            Stop-ControlledServices
            # The snapshot can contain service-owned files (notably
            # persistent\data\mqtt\mosquitto.db) whose explicit legacy DACL was
            # preserved when the backup was created. Normalize only this already
            # validated BIO-EMS backup tree before reading it for recovery.
            Remove-DeviceProvisionerWhenAbsentFromSnapshot $pendingBackup
            Grant-LifecycleTreeRestoreAccess $pendingBackup
            # Directory inheritance is insufficient for legacy Mosquitto files
            # with a protected explicit DACL. Reclaim the exact source and
            # destination persistence files before robocopy attempts replacement.
            Grant-LifecycleFileReadAccess (Join-Path $pendingBackup "persistent\data\mqtt\mosquitto.db")
            Grant-LifecycleFileReadAccess (Join-Path $persistent "data\mqtt\mosquitto.db")
            Invoke-Robocopy (Join-Path $pendingBackup "application") $application
            foreach ($name in @("config", "data", "licensing")) {
                $source = Join-Path $pendingBackup "persistent\$name"
                if (Test-Path -LiteralPath $source) { Invoke-Robocopy $source (Join-Path $persistent $name) }
            }

            $recoveryStartOrder = @($services)
            [array]::Reverse($recoveryStartOrder)
            foreach ($service in $recoveryStartOrder) { Start-Service -Name $service -ErrorAction Stop }

            $healthArgs = @{
                ApplicationRoot = $application
                PersistentRoot = $persistent
            }
            if ($PilotMode) { $healthArgs.PilotMode = $true }
            # Test-PostInstallHealth emits a terminating error on failure. Do not
            # inspect $LASTEXITCODE here: successful robocopy values 1-7 remain in
            # the session and would turn a PASS health result into a false failure.
            & (Join-Path $application "installer\Test-PostInstallHealth.ps1") @healthArgs

            $pendingState.state = "PREVIOUS_SNAPSHOT_RECOVERED"
            Write-Utf8 (Join-Path $persistent "logs\last-lifecycle.json") $pendingState
            Remove-Item -LiteralPath $pointer -Force
        }

        Stop-ControlledServices

        # Older BIO-EMS releases protected ProgramData with ACLs that can deny an
        # elevated installer from creating a lifecycle snapshot. Repair only the
        # product-owned backup/log roots needed by the update transaction; do not
        # relax customer data/config/licensing ACLs.
        $backupRoot = Join-Path $persistent "backups"
        $logsRoot = Join-Path $persistent "logs"
        Grant-LifecycleAdministratorAccess $backupRoot
        Grant-LifecycleAdministratorAccess $logsRoot

        # Legacy installs can leave service-owned child trees without an
        # inheritable Administrators ACE even though the current installer ACL
        # contract grants Administrators full control. Services are stopped at
        # this point, so normalize read access only on the BIO-EMS-owned roots
        # that must be captured by the verified lifecycle snapshot.
        foreach ($snapshotRootName in @("config", "data", "licensing")) {
            $snapshotRoot = Join-Path $persistent $snapshotRootName
            if (Test-Path -LiteralPath $snapshotRoot -PathType Container) {
                Grant-LifecycleAdministratorAccess $snapshotRoot
            }
        }
        # Existing child files may carry protected explicit ACLs from older
        # releases, so granting only on the root is insufficient. Normalize the
        # existing snapshot tree to the same Administrators/SYSTEM access model
        # used by current BIO-EMS installations.
        foreach ($snapshotRootName in @("config", "data", "licensing")) {
            $snapshotRoot = Join-Path $persistent $snapshotRootName
            if (Test-Path -LiteralPath $snapshotRoot -PathType Container) {
                & icacls.exe $snapshotRoot /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" /T /C /Q | Out-Null
                if ($LASTEXITCODE -ne 0) {
                    throw "Unable to normalize legacy BIO-EMS snapshot ACLs for $snapshotRoot (icacls exit code $LASTEXITCODE)"
                }
            }
        }

        # Mosquitto persistence files created by legacy service-SID installs can
        # retain a protected owner/DACL that ignores parent grants. The broker is
        # fully stopped above, so take ownership of this BIO-EMS-owned persistence
        # file and grant SYSTEM/Administrators full access before snapshotting it.
        Grant-LifecycleFileReadAccess (Join-Path $persistent "data\mqtt\mosquitto.db")

        $backup = Join-Path $backupRoot ("lifecycle-" + (Get-Date).ToUniversalTime().ToString("yyyyMMddTHHmmssZ"))
        Invoke-Robocopy $application (Join-Path $backup "application")
        foreach ($name in @("config", "data", "licensing")) {
            $source = Join-Path $persistent $name
            if (Test-Path -LiteralPath $source) { Invoke-Robocopy $source (Join-Path $backup "persistent\$name") }
        }
        $manifest = [ordered]@{ schemaVersion = 1; createdAt = (Get-Date).ToUniversalTime().ToString("o"); application = Get-Manifest (Join-Path $backup "application"); persistent = Get-Manifest (Join-Path $backup "persistent") }
        Write-Utf8 (Join-Path $backup "backup-manifest.json") $manifest
        Write-Utf8 $pointer ([ordered]@{ schemaVersion = 1; backupPath = $backup; state = "VERIFIED_BACKUP_READY" })
        Remove-Item -LiteralPath $diagnostic -Force -ErrorAction SilentlyContinue
        Write-Host "DEP-01-05 verified pre-update backup: PASS"
        exit 0
    } catch {
        $detail = "BIO-EMS PreUpdate failed at $((Get-Date).ToUniversalTime().ToString('o')): $($_.Exception.Message)"
        [IO.File]::WriteAllText($diagnostic, $detail, (New-Object Text.UTF8Encoding($false)))
        $startOrder = @($services)
        [array]::Reverse($startOrder)
        foreach ($service in $startOrder) { Start-Service -Name $service -ErrorAction SilentlyContinue }
        Write-Error "$detail Diagnostic: $diagnostic"
        exit 42
    }
}

if ($Mode -eq "PostUpdate") {
    if (-not (Test-Path -LiteralPath $pointer -PathType Leaf)) { throw "Verified lifecycle backup pointer is missing" }
    $state = Get-Content -LiteralPath $pointer -Raw | ConvertFrom-Json
    $backup = [IO.Path]::GetFullPath($state.backupPath)
    $backupRootPath = [IO.Path]::GetFullPath((Join-Path $persistent "backups"))
    $backupName = Split-Path -Leaf $backup
    if ($state.state -ne "VERIFIED_BACKUP_READY" -or
        -not [string]::Equals((Split-Path -Parent $backup), $backupRootPath, [StringComparison]::OrdinalIgnoreCase) -or
        $backupName -notmatch '^lifecycle-\d{8}T\d{6}Z$' -or
        -not (Get-CheckedRetirementItem $persistent ("backups\" + $backupName + "\backup-manifest.json"))) {
        throw "Lifecycle backup is invalid"
    }
    try {
        Repair-BackendIdentityProvisioning
        Ensure-DeviceProvisionerService
        Ensure-RestoreWorkerService
        $startOrder = @($services)
        [array]::Reverse($startOrder)
        foreach ($service in $startOrder) { Start-Service -Name $service -ErrorAction Stop }
        $healthArgs = @{
            ApplicationRoot = $application
            PersistentRoot = $persistent
        }
        if ($PilotMode) { $healthArgs.PilotMode = $true }
        # The health script uses terminating errors as its failure contract;
        # $LASTEXITCODE may still contain a successful non-zero robocopy result.
        & (Join-Path $application "installer\Test-PostInstallHealth.ps1") @healthArgs
        # Only old deploy-owned paths backed up byte-for-byte can disappear
        # from the active install. The persistent data snapshot is untouched.
        $retired = @(Remove-RetiredAcquisitionPayload $application $backup)
        $state | Add-Member -NotePropertyName retiredAcquisitionPayload -NotePropertyValue $retired -Force
        $state.state = "UPDATE_HEALTH_VERIFIED"
        Write-Utf8 (Join-Path $persistent "logs\last-lifecycle.json") $state
        Remove-Item -LiteralPath $pointer -Force
    } catch {
        $updateFailure = $_.Exception.Message
        Write-Utf8 (Join-Path $persistent "logs\post-update-failure.json") ([ordered]@{
            state = "UPDATE_VERIFICATION_FAILED"; error = $updateFailure; backupPath = $backup
            failedAt = [DateTime]::UtcNow.ToString("o")
        })
        Stop-ControlledServices
        Remove-DeviceProvisionerWhenAbsentFromSnapshot $backup
        Grant-LifecycleTreeRestoreAccess $backup
        Grant-LifecycleFileReadAccess (Join-Path $backup "persistent\data\mqtt\mosquitto.db")
        Grant-LifecycleFileReadAccess (Join-Path $persistent "data\mqtt\mosquitto.db")
        Invoke-Robocopy (Join-Path $backup "application") $application
        foreach ($name in @("config", "data", "licensing")) {
            $source = Join-Path $backup "persistent\$name"
            if (Test-Path -LiteralPath $source) { Invoke-Robocopy $source (Join-Path $persistent $name) }
        }
        $restoreStartOrder = @($services)
        [array]::Reverse($restoreStartOrder)
        foreach ($service in $restoreStartOrder) { Start-Service -Name $service -ErrorAction SilentlyContinue }
        throw "Update verification failed and the previous application/data snapshot was restored: $updateFailure"
    }
    Write-Host "DEP-01-05 update lifecycle: PASS"
    exit 0
}

Stop-ControlledServices
foreach ($service in $services) {
    $wrapper = Join-Path $application "services\$service.exe"
    if (Test-Path -LiteralPath $wrapper) { & $wrapper uninstall 2>$null | Out-Null }
}
Get-NetFirewallRule -DisplayName "BIO-EMS HTTPS" -ErrorAction SilentlyContinue | Remove-NetFirewallRule
$certificateEvidence = Join-Path $persistent "config\tls-certificate.json"
if (Test-Path -LiteralPath $certificateEvidence) {
    try {
        # BIO-EMS protects persistent configuration with restrictive ACLs. The
        # uninstall lifecycle must be able to read its own TLS evidence before
        # Inno removes the application payload.
        & icacls.exe $certificateEvidence /grant "*S-1-5-32-544:(R)" /C /Q | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Unable to grant temporary administrator read access to TLS certificate evidence" }

        $thumbprint = (Get-Content -LiteralPath $certificateEvidence -Raw | ConvertFrom-Json).thumbprint
        if ($thumbprint) {
            foreach ($store in @("Cert:\LocalMachine\My", "Cert:\LocalMachine\Root")) {
                Get-ChildItem $store | Where-Object Thumbprint -eq $thumbprint | Remove-Item -Force
            }
        }
    } catch {
        throw "Unable to remove BIO-EMS TLS certificate: $($_.Exception.Message)"
    }
}
$evidence = [ordered]@{ schemaVersion = 1; state = "APPLICATION_REMOVED_DATA_RETAINED"; retainedRoot = $persistent; completedAt = (Get-Date).ToUniversalTime().ToString("o") }
Write-Utf8 (Join-Path $persistent "logs\uninstall-retention.json") $evidence
Write-Host "BIO-EMS application removed; customer data and licensing identity retained"
