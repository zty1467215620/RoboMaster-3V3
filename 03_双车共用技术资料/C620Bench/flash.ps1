[CmdletBinding(DefaultParameterSetName = 'Probe')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Program')]
    [switch]$Program,
    [Parameter(Mandatory, ParameterSetName = 'ReadCan')]
    [switch]$ReadCan,
    [Parameter(ParameterSetName = 'ReadCan')]
    [ValidateRange(1, 8)][int[]]$ExpectedIds = @(1, 2, 3, 4),
    [ValidateSet('feedback', 'jog', 'remote', 'web', 'tune', 'chassis')][string]$Firmware = 'feedback'
)

$ErrorActionPreference = 'Stop'
$cubeIde = Get-ChildItem -Path 'C:/ST/STM32CubeIDE_*/STM32CubeIDE/plugins' -Directory -ErrorAction SilentlyContinue
$tool = $cubeIde | Get-ChildItem -Directory -Filter '*externaltools.openocd.win32*' |
    Sort-Object Name -Descending | Select-Object -First 1
$config = $cubeIde | Get-ChildItem -Directory -Filter '*mcu.debug.openocd_*' |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $tool -or -not $config) { throw 'STM32CubeIDE OpenOCD was not found under C:/ST.' }

$exe = Join-Path $tool.FullName 'tools/bin/openocd.exe'
$scripts = Join-Path $config.FullName 'resources/openocd/st_scripts'
$options = @(
    '-s', $scripts, '-f', 'interface/cmsis-dap.cfg', '-c', 'transport select swd',
    '-f', 'target/stm32f4x.cfg', '-c', 'adapter speed 1000'
)
$image = if ($Firmware -eq 'chassis') { 'm2006-chassis' } else { "c620-$Firmware" }
if ($Program) {
    $elf = (Resolve-Path -LiteralPath "$PSScriptRoot/build/$image.elf").Path.Replace('\', '/')
    if ($Firmware -in @('remote','web','tune','chassis')) {
        # Request SYSRESETREQ directly. The wireless probe can lose its link during OpenOCD's reset handshake.
        $options += @('-c', ('program {{{0}}} verify' -f $elf),
            '-c', 'cortex_m vector_catch none; mww 0xE000ED0C 0x05FA0004', '-c', 'shutdown')
    } else {
        $options += @('-c', ('program {{{0}}} verify reset exit' -f $elf))
    }
} elseif ($ReadCan) {
    $toolchain = $cubeIde | Get-ChildItem -Directory -Filter '*gnu-tools-for-stm32*' |
        Sort-Object Name -Descending | Select-Object -First 1
    if (-not $toolchain) { throw 'STM32CubeIDE ARM GCC was not found under C:/ST.' }
    $nm = Join-Path $toolchain.FullName 'tools/bin/arm-none-eabi-nm.exe'
    $symbols = & $nm --defined-only "$PSScriptRoot/build/$image.elf"
    if ($LASTEXITCODE -ne 0) { throw 'Unable to read firmware symbols.' }
    $address = @{}
    foreach ($line in $symbols) {
        if ($line -match '^([0-9a-f]+)\s+\w\s+(Error_Handler|SysTick_Handler|uwTick|c620_active_ids|c620_can_esr|c620_rx_overruns|c620_feedback)$') {
            $address[$Matches[2]] = [Convert]::ToUInt32($Matches[1], 16)
        }
    }
    if ($address.Count -ne 7) { throw 'Missing CAN feedback or firmware identity symbols.' }

    $expectedMask = 0
    foreach ($id in $ExpectedIds) { $expectedMask = $expectedMask -bor (1 -shl ($id - 1)) }
    $check = @'
if {[lindex [read_memory 0x08000008 32 1] 0] != @Error_Handler@ + 1 ||
    [lindex [read_memory 0x0800003C 32 1] 0] != @SysTick_Handler@ + 1} {
    error {Running firmware does not match selected symbols.}
}
set firstTick [lindex [read_memory @uwTick@ 32 1] 0]
set firstMask [lindex [read_memory @c620_active_ids@ 32 1] 0]
set firstOverruns [lindex [read_memory @c620_rx_overruns@ 32 1] 0]
set firstFeedback [read_memory @c620_feedback@ 32 32]
sleep 250
set secondTick [lindex [read_memory @uwTick@ 32 1] 0]
set secondMask [lindex [read_memory @c620_active_ids@ 32 1] 0]
set secondOverruns [lindex [read_memory @c620_rx_overruns@ 32 1] 0]
set secondFeedback [read_memory @c620_feedback@ 32 32]
set esr [lindex [read_memory @c620_can_esr@ 32 1] 0]
echo [list {CAN active masks} $firstMask $secondMask {ESR} $esr {RX overruns} $firstOverruns $secondOverruns]
set pass [expr {$secondTick != $firstTick && $firstMask == @ExpectedMask@ &&
    $secondMask == @ExpectedMask@ && $firstOverruns == $secondOverruns && ($esr & 7) == 0}]
for {set n 0} {$n < 8} {incr n} {
    set bit [expr {1 << $n}]
    if {(($firstMask | $secondMask | @ExpectedMask@) & $bit) == 0} { continue }
    set offset [expr {$n * 4}]
    set before [lindex $firstFeedback $offset]
    set after [lindex $secondFeedback $offset]
    set rpm [expr {([lindex $secondFeedback [expr {$offset + 2}]] >> 16) & 65535}]
    if {$rpm >= 32768} { incr rpm -65536 }
    echo [list ID [expr {$n + 1}] {online} [expr {($secondMask & $bit) != 0}] {frames} $before $after {rotor rpm} $rpm]
    if {(@ExpectedMask@ & $bit) != 0 && $after <= $before} { set pass 0 }
}
if {!$pass} { error {CAN feedback check failed.} }
echo {CAN feedback check passed.}
'@
    foreach ($name in $address.Keys) { $check = $check.Replace("@$name@", "0x{0:x}" -f $address[$name]) }
    $check = $check.Replace('@ExpectedMask@', [string]$expectedMask)
    $options += @('-c', 'init', '-c', $check, '-c', 'shutdown')
} else {
    $options += @('-c', 'init; shutdown')
}
& $exe @options
exit $LASTEXITCODE
