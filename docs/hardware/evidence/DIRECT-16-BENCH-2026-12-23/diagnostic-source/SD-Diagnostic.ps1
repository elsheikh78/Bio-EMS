param([ValidateSet('flash','restore','capture')][string]$Action)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$Tool = Join-Path $PSScriptRoot 'esptool.exe'
$Image = Join-Path $PSScriptRoot 'bioems_sd_diagnostic.bin'
$Recovery = Join-Path $PSScriptRoot 'RECOVERY'
$Port = $null
$Baud = 230400
function Invoke-ESP([string[]]$ArgsToRun) {
    & $Tool --chip esp32s3 --port $Port --baud $Baud @ArgsToRun
    if ($LASTEXITCODE -ne 0) { throw "esptool stopped (exit $LASTEXITCODE). No erase-all is used. Keep the recovery folder." }
}
function Select-Port([string]$Prompt) {
    $ports = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object)
    if ($ports.Count -eq 0) { throw 'No COM ports found.' }
    Write-Host ('Available COM ports: ' + ($ports -join ', '))
    $selected = (Read-Host $Prompt).Trim().ToUpperInvariant()
    if ($ports -notcontains $selected) { throw 'Selected COM port is not present.' }
    return $selected
}
function Get-DeviceMAC {
    $output = & $Tool --chip esp32s3 --port $Port --baud 115200 read-mac 2>&1
    $exit = $LASTEXITCODE
    $output | ForEach-Object { Write-Host $_ }
    if ($exit -ne 0) { throw 'Could not read chip identity.' }
    $match = [regex]::Match(($output -join "`n"), '(?im)^\s*(?:MAC|BASE MAC)\s*:\s*([0-9A-Fa-f]{2}(?::[0-9A-Fa-f]{2}){5})')
    if (-not $match.Success) { throw 'MAC was not found in output; stopping.' }
    return $match.Groups[1].Value.ToLowerInvariant()
}
function Check-Partition([string]$file) {
    $p = [IO.File]::ReadAllBytes($file)
    if ($p.Length -ne 4096) { throw 'Invalid partition-table read.' }
    $factory = $false; $nvs = $false
    for($i=0;$i -lt $p.Length;$i+=32) {
        $magic = [BitConverter]::ToUInt16($p,$i)
        if ($magic -eq 0xffff -or $magic -eq 0xebeb) { break }
        if ($magic -ne 0x50aa) { throw 'Unexpected partition entry.' }
        $type = $p[$i+2]; $sub = $p[$i+3]
        $offset = [BitConverter]::ToUInt32($p,$i+4)
        $length = [BitConverter]::ToUInt32($p,$i+8)
        if ($type -ne 0 -and $offset -lt 0x187000 -and ([uint64]$offset + $length) -gt 0x10000) { throw 'A data partition overlaps factory APP; stopping.' }
        if ($type -eq 1 -and $sub -eq 2 -and $offset -eq 0x9000 -and $length -eq 0x6000) { $nvs = $true }
        if ($type -eq 0) {
            if ($factory -or $sub -ne 0 -or [BitConverter]::ToUInt32($p,$i+4) -ne 0x10000 -or [BitConverter]::ToUInt32($p,$i+8) -ne 0x177000 -or [BitConverter]::ToUInt32($p,$i+28) -ne 0) { throw 'Not the expected single factory partition. No flash was written.' }
            $factory = $true
        }
    }
    if (-not $factory -or -not $nvs) { throw 'Expected factory partition was not found.' }
}
function Check-App([string]$file,[string]$project) {
    $p = [IO.File]::ReadAllBytes($file)
    if ($p.Length -lt 256 -or $p[0] -ne 0xe9 -or [BitConverter]::ToUInt32($p,32) -ne [uint32]2882360370) { throw 'Invalid ESP application image.' }
    $name = [Text.Encoding]::ASCII.GetString($p,80,32).Trim([char]0)
    if ($name -ne $project) { throw "Unexpected application: $name (expected $project)." }
}
try {
    Write-Host 'BIO-EMS SD-only diagnostic; no NVS/RTC/SD data write.' -ForegroundColor Cyan
    Write-Host 'Close Hardware Tester. Keep SD VCC and ESP32 on their separate supplies with common GND.'
    if ($Action -eq 'capture') {
        $Port = Select-Port 'COM port used for reading serial (e.g. COM4)'
        $f = Join-Path $PSScriptRoot ('SD-DIAG-RESULT-' + (Get-Date -Format yyyyMMdd-HHmmss) + '.txt')
        $p = [IO.Ports.SerialPort]::new($Port,115200,[IO.Ports.Parity]::None,8,[IO.Ports.StopBits]::One)
        $p.DtrEnable=$false; $p.RtsEnable=$false
        $log = [IO.StreamWriter]::new($f,$false,[Text.Encoding]::UTF8); $log.AutoFlush=$true
        try {
            $p.Open()
            Write-Host 'READY: Press RST once if no text appears. Capturing for 35 seconds.'
            $t=[Diagnostics.Stopwatch]::StartNew()
            while($t.Elapsed.TotalSeconds -lt 35) { $s=$p.ReadExisting(); if($s.Length) { [Console]::Write($s);$log.Write($s) }; Start-Sleep -Milliseconds 40 }
        } finally { $p.Dispose(); $log.Dispose() }
        Write-Host "Saved: $f" -ForegroundColor Green
        exit 0
    }
    if (-not (Test-Path -LiteralPath $Tool -PathType Leaf)) { throw 'Missing esptool.exe. Extract the entire ZIP.' }
    $Port = Select-Port 'Enter the COM used successfully for FLASH (e.g. UART COM6)'
    $mac = Get-DeviceMAC
    $table = Join-Path $PSScriptRoot ('partition-' + $mac.Replace(':','') + '.bin')
    Invoke-ESP @('read-flash','0x8000','0x1000',$table)
    Check-Partition $table
    $tablehash = (Get-FileHash -LiteralPath $table -Algorithm SHA256).Hash
    $backup = Join-Path $Recovery 'original-app.bin'
    $meta = Join-Path $Recovery 'backup.json'
    if ($Action -eq 'flash') {
        if (Test-Path -LiteralPath $Recovery) { throw 'Recovery already exists. Do not overwrite it. Restore first; use a fresh extracted folder for a new test.' }
        Check-App $Image 'bioems_sd_diagnostic'
        $imagehash = (Get-FileHash -LiteralPath $Image -Algorithm SHA256).Hash
        $expected = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'diagnostic.sha256') -Raw).Trim()
        if ($expected -ne $imagehash) { throw 'Diagnostic binary hash mismatch.' }
        if ((Get-Item -LiteralPath $Image).Length -gt 0x177000) { throw 'Diagnostic image exceeds partition.' }
        Write-Host 'Backing up the exact existing operating APP partition (can take 1-2 minutes).'
        New-Item -ItemType Directory -Path $Recovery | Out-Null
        Invoke-ESP @('read-flash','0x10000','0x177000',$backup)
        if ((Get-Item -LiteralPath $backup).Length -ne 0x177000) { throw 'Incomplete backup.' }
        Check-App $backup 'bioems_site_controller'
        Invoke-ESP @('verify-flash','0x10000',$backup)
        @{mac=$mac;sha256=(Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash;partitionSha256=$tablehash} | ConvertTo-Json | Set-Content -LiteralPath $meta -Encoding ASCII
        Write-Host 'Verified recovery backup. Keep the RECOVERY folder!' -ForegroundColor Green
        if ((Read-Host 'Type FLASH to replace only the factory app temporarily') -cne 'FLASH') { throw 'Cancelled before writing.' }
        Invoke-ESP @('write-flash','0x10000',$Image)
        Invoke-ESP @('verify-flash','0x10000',$Image)
        Write-Host 'SD DIAGNOSTIC flashed and verified. Run Capture-SD-Diagnostic.cmd next.' -ForegroundColor Green
    } else {
        if (-not (Test-Path -LiteralPath $meta -PathType Leaf)) { throw 'No verified recovery manifest. Cannot restore.' }
        $m=Get-Content -LiteralPath $meta -Raw | ConvertFrom-Json
        if ($m.mac -ne $mac -or $m.partitionSha256 -ne $tablehash) { throw 'Recovery is for a different board or partition layout.' }
        Check-App $backup 'bioems_site_controller'
        if ((Get-Item -LiteralPath $backup).Length -ne 0x177000 -or (Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash -ne $m.sha256) { throw 'Recovery file integrity check failed.' }
        if ((Read-Host 'Type RESTORE to return this board to its original operating APP') -cne 'RESTORE') { throw 'Cancelled before writing.' }
        Invoke-ESP @('write-flash','0x10000',$backup)
        Invoke-ESP @('verify-flash','0x10000',$backup)
        Write-Host 'Original operating firmware restored and verified. Keep your recovery folder.' -ForegroundColor Green
    }
    exit 0
} catch {
    Write-Host ('STOP: ' + $_.Exception.Message) -ForegroundColor Yellow
    exit 1
}
