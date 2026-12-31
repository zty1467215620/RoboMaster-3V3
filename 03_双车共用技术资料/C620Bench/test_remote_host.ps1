$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/remote_link.ps1"

$command = New-RemoteCommand 2 @(100,-100,0,300) 0x12345678
if ([BitConverter]::ToString($command) -ne 'C6-20-02-64-00-9C-FF-00-00-2C-01-78-56-34-12-2F-10') {
    throw 'Command frame is incompatible with the firmware.'
}

$packet = [byte[]]@(0xc6,0x21,1,15,0,100,0,156,255,0,0,44,1,90,0,161,255,0,0,43,1,7,0,0x78,0x56,0x34,0x12,0x11,0x22,0x43,0x87,0x12,0xe9)
$buffer = [Collections.Generic.List[byte]]::new()
$buffer.AddRange([byte[]]@(0xff,0xc6))
$buffer.AddRange([byte[]]$packet[0..6])
if ($null -ne (Read-RemotePacket $buffer)) { throw 'Accepted partial telemetry.' }
$buffer.AddRange([byte[]]$packet[7..32])
$status = Read-RemotePacket $buffer
if (-not $status.Armed -or $status.Online -ne 15 -or $status.Received -ne 7 -or
    ($status.Target -join ',') -ne '100,-100,0,300' -or ($status.Rpm -join ',') -ne '90,-95,0,299' -or
    $status.Offer -ne 0x12345678 -or $status.ArmAck -ne 2269323793) {
    throw 'Telemetry misinterpreted.'
}
$packet[32] = 0
$buffer.AddRange($packet)
if ($null -ne (Read-RemotePacket $buffer)) { throw 'Accepted a corrupt status frame.' }
$modeTargets = Get-RemoteTargets @{ A=$true; Q=$true } 0 120
if (($modeTargets -join ',') -ne '-120,120,0,0') { throw 'Combined X-drive sign order is wrong.' }
if (((Get-RemoteTargets @{ S=$true } 3 120) -join ',') -ne '0,0,-120,0') {
    throw 'Left-rear motor addressing is wrong.'
}
Write-Output 'Host serial framing, telemetry and keyboard mixing passed.'
