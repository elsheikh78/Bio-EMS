$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$Tool=Join-Path $PSScriptRoot 'esptool.exe'
$Recovery=Join-Path $PSScriptRoot 'RECOVERY'
$Meta=Join-Path $Recovery 'backup.json'
$Backup=Join-Path $Recovery 'original-app.bin'
$Image=Join-Path $PSScriptRoot 'bioems_site_controller_sdbench.bin'
$Port=$null
function Invoke-ESP([string[]]$ArgsToRun) {
    & $Tool --chip esp32s3 --port $Port --baud 230400 @ArgsToRun
    if($LASTEXITCODE -ne 0) { throw "esptool stopped (exit $LASTEXITCODE); keep RECOVERY." }
}
try {
    Write-Host 'BIO-EMS pilot.15 SD bench candidate; APP-only. Keep the original RECOVERY.' -ForegroundColor Cyan
    foreach($p in @($Tool,$Meta,$Backup,$Image)) {
        if(-not(Test-Path -LiteralPath $p -PathType Leaf)) { throw 'Extract this ZIP into the previous SD diagnostic folder (containing esptool.exe and RECOVERY).' }
    }
    $m=Get-Content -LiteralPath $Meta -Raw | ConvertFrom-Json
    if((Get-Item -LiteralPath $Backup).Length -ne 0x177000 -or (Get-FileHash -LiteralPath $Backup -Algorithm SHA256).Hash -ne $m.sha256) { throw 'Original recovery backup is missing or corrupt. Not flashing.' }
    $img=[IO.File]::ReadAllBytes($Image)
    if($img.Length -lt 256 -or $img.Length -gt 0x177000 -or $img[0] -ne 0xe9 -or [BitConverter]::ToUInt32($img,32) -ne [uint32]2882360370) { throw 'Invalid candidate APP image.' }
    if([Text.Encoding]::ASCII.GetString($img,80,32).Trim([char]0) -ne 'bioems_site_controller' -or [Text.Encoding]::ASCII.GetString($img,48,32).Trim([char]0) -ne 'pilot.15-sdbench.1') { throw 'Unexpected APP project/version.' }
    if((Get-FileHash -LiteralPath $Image -Algorithm SHA256).Hash -ne (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'sdbench.sha256') -Raw).Trim()) { throw 'Candidate hash mismatch.' }
    Write-Host 'Close Hardware Tester, keep the SECOND tested SD card inserted, keep both supplies stable.'
    $ports=@([IO.Ports.SerialPort]::GetPortNames() | Sort-Object)
    if($ports.Count -eq 0) { throw 'No COM ports found.' }
    Write-Host ('Available COM ports: '+($ports -join ', '))
    $Port=(Read-Host 'Select the same working flash COM port (e.g. COM4)').Trim().ToUpperInvariant()
    if($ports -notcontains $Port) { throw 'Selected COM missing.' }
    $out=& $Tool --chip esp32s3 --port $Port --baud 115200 read-mac 2>&1
    $rc=$LASTEXITCODE
    $out|ForEach-Object { Write-Host $_ }
    $match=[regex]::Match(($out -join "`n"),'(?im)^\s*(?:MAC|BASE MAC)\s*:\s*([0-9A-Fa-f]{2}(?::[0-9A-Fa-f]{2}){5})')
    if($rc -ne 0 -or -not $match.Success -or $match.Groups[1].Value.ToLowerInvariant() -ne $m.mac) { throw 'Different board or MAC read failed. No write performed.' }
    $table=Join-Path $PSScriptRoot 'sdbench-partition-check.bin'
    Invoke-ESP @('read-flash','0x8000','0x1000',$table)
    if((Get-Item -LiteralPath $table).Length -ne 4096 -or (Get-FileHash -LiteralPath $table -Algorithm SHA256).Hash -ne $m.partitionSha256) { throw 'Partition changed after backup. No write performed.' }
    if((Read-Host 'Type FLASH to install the SD operating bench candidate (APP only)') -cne 'FLASH') { throw 'Cancelled before write.' }
    Invoke-ESP @('write-flash','0x10000',$Image)
    Invoke-ESP @('verify-flash','0x10000',$Image)
    Write-Host 'SD operating bench APP installed and verified. Use Capture-SD-Diagnostic.cmd to capture boot; press RST once when ready. Then verify in Hardware Tester.' -ForegroundColor Green
    exit 0
} catch { Write-Host ('STOP: '+$_.Exception.Message) -ForegroundColor Yellow; exit 1 }
