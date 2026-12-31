function Get-RemoteCrc([byte[]]$Data, [int]$Length) {
    $crc = 0xffff
    for ($i = 0; $i -lt $Length; $i++) {
        $crc = $crc -bxor ([int]$Data[$i] -shl 8)
        for ($bit = 0; $bit -lt 8; $bit++) {
            $top = $crc -band 0x8000
            $crc = ($crc -shl 1) -band 0xffff
            if ($top) { $crc = $crc -bxor 0x1021 }
        }
    }
    return $crc
}

function New-RemoteCommand([byte]$Opcode, [int16[]]$Target = @(0,0,0,0), [uint32]$Offer = 0) {
    $packet = [byte[]]::new(17)
    $packet[0] = 0xc6
    $packet[1] = 0x20
    $packet[2] = $Opcode
    for ($i = 0; $i -lt 4; $i++) {
        [BitConverter]::GetBytes($Target[$i]).CopyTo($packet, 3 + 2 * $i)
    }
    [BitConverter]::GetBytes($Offer).CopyTo($packet, 11)
    [BitConverter]::GetBytes([uint16](Get-RemoteCrc $packet 15)).CopyTo($packet, 15)
    return ,$packet
}

function Read-RemotePacket([Collections.Generic.List[byte]]$Buffer) {
    while ($Buffer.Count -ge 2) {
        if ($Buffer[0] -ne 0xc6 -or $Buffer[1] -ne 0x21) {
            $Buffer.RemoveAt(0)
            continue
        }
        if ($Buffer.Count -lt 33) { return }
        $packet = $Buffer.GetRange(0,33).ToArray()
        if ((Get-RemoteCrc $packet 31) -ne [BitConverter]::ToUInt16($packet,31)) {
            $Buffer.RemoveAt(0)
            continue
        }
        $Buffer.RemoveRange(0,33)
        [pscustomobject]@{
            Armed = $packet[2] -eq 1
            Online = [int]$packet[3]
            Ready = $packet[4] -eq 1
            Target = @(0..3 | ForEach-Object { [BitConverter]::ToInt16($packet, 5 + 2 * $_) })
            Rpm = @(0..3 | ForEach-Object { [BitConverter]::ToInt16($packet, 13 + 2 * $_) })
            Received = [BitConverter]::ToUInt16($packet,21)
            Offer = [BitConverter]::ToUInt32($packet,23)
            ArmAck = [BitConverter]::ToUInt32($packet,27)
        }
    }
}

function Read-RemotePort([IO.Ports.SerialPort]$Port, [Collections.Generic.List[byte]]$Buffer) {
    $available = [Math]::Min(1024,$Port.BytesToRead)
    if ($available -gt 0) {
        $bytes = [byte[]]::new($available)
        $n = $Port.Read($bytes,0,$available)
        if ($n -gt 0) { $Buffer.AddRange([byte[]]$bytes[0..($n - 1)]) }
    }
    Read-RemotePacket $Buffer
}

function Get-RemoteTargets([hashtable]$Keys, [int]$Mode, [int]$Speed) {
    $forward = [int]$Keys.ContainsKey('W') - [int]$Keys.ContainsKey('S')
    if ($Mode -gt 0) {
        $targets = [int16[]]::new(4)
        $targets[$Mode - 1] = $Speed * $forward
        return ,$targets
    }
    $left = [int]$Keys.ContainsKey('A') - [int]$Keys.ContainsKey('D')
    $ccw = [int]$Keys.ContainsKey('Q') - [int]$Keys.ContainsKey('E')
    $mix = @(($forward - $left - $ccw), ($forward + $left + $ccw),
             ($forward + $left - $ccw), ($forward - $left + $ccw))
    $peak = 1
    foreach ($wheel in $mix) { $peak = [Math]::Max($peak, [Math]::Abs($wheel)) }
    return ,([int16[]]@($mix | ForEach-Object { $Speed * $_ / $peak }))
}

function Open-RemotePort([string]$Name) {
    $port = [IO.Ports.SerialPort]::new($Name,115200,[IO.Ports.Parity]::None,8,[IO.Ports.StopBits]::One)
    try {
        $port.ReadTimeout = 30
        $port.WriteTimeout = 50
        $port.Open()
        return $port
    } catch {
        $port.Dispose()
        throw
    }
}

function Send-RemoteCommand([IO.Ports.SerialPort]$Port, [byte]$Opcode, [int16[]]$Target = @(0,0,0,0), [uint32]$Offer = 0) {
    $packet = New-RemoteCommand $Opcode $Target $Offer
    $Port.Write($packet,0,$packet.Length)
}
