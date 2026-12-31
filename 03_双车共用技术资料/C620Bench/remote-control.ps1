[CmdletBinding()]
param([string]$PortName = 'COM8', [switch]$Check)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/remote_link.ps1"

if ($Check) {
    $port = Open-RemotePort $PortName
    try {
        $buffer = [Collections.Generic.List[byte]]::new()
        $deadline = [Diagnostics.Stopwatch]::StartNew()
        $baseline = $null
        while ($null -eq $baseline -and $deadline.ElapsedMilliseconds -lt 2000) {
            $baseline = Read-RemotePort $port $buffer | Select-Object -Last 1
            Start-Sleep -Milliseconds 25
        }
        if ($null -eq $baseline) { throw "No valid telemetry from $PortName." }
        if ($baseline.Armed -or $baseline.Online -ne 0) {
            throw 'The no-power check requires every C620 to be offline and the controller disarmed.'
        }
        if ($baseline.Offer -eq 0) { throw 'The board did not provide a fresh command token.' }
        Send-RemoteCommand $port 2 @(150,-150,150,-150)
        Send-RemoteCommand $port 1 -Offer $baseline.Offer
        $deadline.Restart()
        while ($deadline.ElapsedMilliseconds -lt 1500) {
            foreach ($reply in (Read-RemotePort $port $buffer)) {
                if ($reply.Online -ne 0 -or $reply.Armed -or ($reply.Target -join ',') -ne '0,0,0,0') {
                    throw 'The controller entered an unexpected state during the no-power check.'
                }
                if ((($reply.Received - $baseline.Received) -band 0xffff) -eq 2) {
                    Write-Output "$PortName passed. Board received both commands and stayed disarmed with four zero targets."
                    return
                }
            }
            Start-Sleep -Milliseconds 25
        }
        throw 'Status arrived, but the board did not acknowledge both test commands.'
    } finally {
        $port.Dispose()
    }
}

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -Name Keyboard -Namespace C620Bench -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern short GetAsyncKeyState(int key);
'@
[Windows.Forms.Application]::EnableVisualStyles()

$form = [Windows.Forms.Form]@{
    Text = 'RoboMaster motor bench'
    ClientSize = [Drawing.Size]::new(590,365)
    MinimumSize = [Drawing.Size]::new(606,405)
    StartPosition = 'CenterScreen'
    Font = [Drawing.Font]::new('Segoe UI',10)
    KeyPreview = $true
}
$panel = [Windows.Forms.FlowLayoutPanel]@{
    Dock = 'Fill'
    FlowDirection = 'TopDown'
    WrapContents = $false
    Padding = [Windows.Forms.Padding]::new(16)
}
$form.Controls.Add($panel)
$connection = [Windows.Forms.FlowLayoutPanel]@{ Width = 550; Height = 38; WrapContents = $false }
$ports = [Windows.Forms.ComboBox]@{ Width = 100; Text = $PortName }
$ports.Items.AddRange([object[]]@([IO.Ports.SerialPort]::GetPortNames() | Sort-Object))
$connect = [Windows.Forms.Button]@{ Text = 'Connect'; Width = 105; Height = 30 }
$connection.Controls.AddRange(@($ports,$connect))
$panel.Controls.Add($connection)
$statusLabel = [Windows.Forms.Label]@{ Text = 'Disconnected'; Width = 540; Height = 28 }
$panel.Controls.Add($statusLabel)
$controls = [Windows.Forms.FlowLayoutPanel]@{ Width = 550; Height = 38; WrapContents = $false }
$mode = [Windows.Forms.ComboBox]@{ Width = 160; DropDownStyle = 'DropDownList' }
$mode.Items.AddRange(@('Four-wheel X mix','1 - Front left','2 - Front right','3 - Rear left','4 - Rear right'))
$mode.SelectedIndex = 0
$speed = [Windows.Forms.NumericUpDown]@{ Width = 70; Minimum = 20; Maximum = 300; Value = 100; Increment = 20 }
$arm = [Windows.Forms.Button]@{ Text = 'Enable'; Width = 90; Height = 30; Enabled = $false }
$stop = [Windows.Forms.Button]@{ Text = 'Stop'; Width = 90; Height = 30; Enabled = $false }
$controls.Controls.AddRange(@($mode,$speed,$arm,$stop))
$panel.Controls.Add($controls)
$panel.Controls.Add([Windows.Forms.Label]@{
    Text = 'Rotor RPM setting. Hold W/S, A/D or Q/E. Space disables output.'
    Width = 540; Height = 28
})
$table = [Windows.Forms.ListView]@{
    Width = 540; Height = 155; View = 'Details'; FullRowSelect = $true
    GridLines = $true; TabStop = $false; HeaderStyle = 'Nonclickable'
}
[void]$table.Columns.Add('Motor',165)
[void]$table.Columns.Add('CAN',95)
[void]$table.Columns.Add('Target RPM',130)
[void]$table.Columns.Add('Actual RPM',135)
foreach ($motor in @('1  Front left','2  Front right','3  Rear left','4  Rear right')) {
    [void]$table.Items.Add([Windows.Forms.ListViewItem]::new([string[]]@($motor,'--','--','--')))
}
$panel.Controls.Add($table)

$state = @{
    Port = $null; Buffer = [Collections.Generic.List[byte]]::new()
    Status = $null; LastStatus = -1000L; LastSentOffer = 0
    ArmOffer = 0
    Enabled = $false; PendingUntil = 0L; Clock = [Diagnostics.Stopwatch]::StartNew()
}

function Get-PressedMotionKeys {
    $pressed = @{}
    foreach ($key in @('W','A','S','D','Q','E')) {
        $code = [int][char]$key
        if (([C620Bench.Keyboard]::GetAsyncKeyState($code) -band 0x8000) -ne 0) {
            $pressed[$key] = $true
        }
    }
    return $pressed
}

function Stop-RemoteOutput {
    $state.Enabled = $false
    $state.PendingUntil = 0L
    $state.ArmOffer = 0
    if ($null -ne $state.Port -and $state.Port.IsOpen) {
        try { Send-RemoteCommand $state.Port 3 } catch { $statusLabel.Text = $_.Exception.Message }
    }
}

function Disconnect-RemotePort {
    Stop-RemoteOutput
    if ($null -ne $state.Port) { $state.Port.Dispose() }
    $state.Port = $null
    $state.Status = $null
    $state.Buffer.Clear()
    $state.LastStatus = -1000L
    $connect.Text = 'Connect'
    $ports.Enabled = $true
    $arm.Enabled = $false
    $stop.Enabled = $false
    $mode.Enabled = $true
    $speed.Enabled = $true
    for ($i = 0; $i -lt 4; $i++) {
        for ($column = 1; $column -le 3; $column++) { $table.Items[$i].SubItems[$column].Text = '--' }
    }
}

$connect.Add_Click({
    if ($null -ne $state.Port) {
        Disconnect-RemotePort
        $statusLabel.Text = 'Disconnected'
        return
    }
    try {
        $state.Port = Open-RemotePort $ports.Text.Trim()
        Send-RemoteCommand $state.Port 3
        $connect.Text = 'Disconnect'
        $ports.Enabled = $false
        $stop.Enabled = $true
        $statusLabel.Text = 'Waiting for board telemetry'
    } catch {
        Disconnect-RemotePort
        $statusLabel.Text = $_.Exception.Message
    }
})
$arm.Add_Click({
    if ($null -eq $state.Port -or $null -eq $state.Status -or -not $state.Status.Ready -or
        $state.Status.Armed -or $state.Status.Offer -eq 0 -or
        $state.Clock.ElapsedMilliseconds - $state.LastStatus -ge 80) { return }
    if ((Get-PressedMotionKeys).Count -ne 0) {
        $statusLabel.Text = 'Release motion keys before enabling.'
        return
    }
    try {
        Send-RemoteCommand $state.Port 1 -Offer $state.Status.Offer
        $state.ArmOffer = $state.Status.Offer
        $state.LastSentOffer = $state.ArmOffer
        $state.PendingUntil = $state.Clock.ElapsedMilliseconds + 130
    } catch {
        Disconnect-RemotePort
        $statusLabel.Text = $_.Exception.Message
    }
})
$stop.Add_Click({ Stop-RemoteOutput })
$form.Add_Deactivate({ Stop-RemoteOutput })
$form.Add_FormClosing({ Disconnect-RemotePort })
$form.Add_KeyDown({
    param($sender,$event)
    $key = $event.KeyCode.ToString()
    if ($key -eq 'Space') {
        Stop-RemoteOutput
        $event.SuppressKeyPress = $true
    } elseif ($key -in @('W','A','S','D','Q','E') -and ($state.Enabled -or $state.PendingUntil -ne 0)) {
        $event.SuppressKeyPress = $true
    }
})

$timer = [Windows.Forms.Timer]@{ Interval = 25 }
$timer.Add_Tick({
    if ($null -eq $state.Port) { return }
    try {
        $now = $state.Clock.ElapsedMilliseconds
        $packet = Read-RemotePort $state.Port $state.Buffer | Select-Object -Last 1
        if ($null -ne $packet) {
            $state.Status = $packet
            $state.LastStatus = $now
            if ($state.PendingUntil -gt $now -and $packet.Armed) {
                if ($packet.ArmAck -eq $state.ArmOffer -and
                    $form.ContainsFocus -and (Get-PressedMotionKeys).Count -eq 0) {
                    $state.Enabled = $true
                    $state.PendingUntil = 0L
                } else {
                    Stop-RemoteOutput
                }
            } elseif ($state.Enabled -and -not $packet.Armed) {
                Stop-RemoteOutput
            }
            for ($i = 0; $i -lt 4; $i++) {
                $online = ($packet.Online -band (1 -shl $i)) -ne 0
                $table.Items[$i].SubItems[1].Text = if ($online) { 'Online' } else { 'Offline' }
                $table.Items[$i].SubItems[2].Text = [string]$packet.Target[$i]
                $table.Items[$i].SubItems[3].Text = if ($online) { [string]$packet.Rpm[$i] } else { '--' }
            }
        }
        if (($state.PendingUntil -ne 0 -and $now -ge $state.PendingUntil) -or
            ($state.Enabled -and (-not $form.ContainsFocus -or $now - $state.LastStatus -ge 250))) {
            Stop-RemoteOutput
        }
        $live = $null -ne $state.Status -and $now - $state.LastStatus -lt 250
        $arm.Enabled = $live -and $state.Status.Ready -and -not $state.Status.Armed -and
            $state.PendingUntil -eq 0 -and $state.Status.Offer -ne 0
        $mode.Enabled = $speed.Enabled = -not ($state.Enabled -or $state.PendingUntil -ne 0)
        $statusLabel.Text = if (-not $live) { 'Waiting for board telemetry' }
            elseif ($state.Enabled) { 'Enabled. Hold a motion key, or press Space to disable.' }
            elseif ($state.PendingUntil -ne 0) { 'Waiting for enable confirmation' }
            elseif ($state.Status.Online -ne 15) { 'Disarmed. Waiting for all four motors.' }
            elseif ($state.Status.Ready) { 'Disarmed. Ready to enable.' }
            else { 'Disarmed. Check motor speed and CAN status.' }
        if ($state.Enabled -and $null -ne $packet -and $packet.Offer -ne 0 -and
            $packet.Offer -ne $state.LastSentOffer) {
            $target = Get-RemoteTargets (Get-PressedMotionKeys) $mode.SelectedIndex ([int]$speed.Value)
            Send-RemoteCommand $state.Port 2 $target $packet.Offer
            $state.LastSentOffer = $packet.Offer
        }
    } catch {
        Disconnect-RemotePort
        $statusLabel.Text = $_.Exception.Message
    }
})

try {
    $timer.Start()
    [void]$form.ShowDialog()
} finally {
    $timer.Dispose()
    $form.Dispose()
}
