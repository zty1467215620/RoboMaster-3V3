[CmdletBinding(DefaultParameterSetName = 'Feedback')]
param(
    [string]$ArmGcc,
    [Parameter(ParameterSetName = 'Chassis')][switch]$Chassis,
    [Parameter(ParameterSetName = 'Dr16')][switch]$Dr16,
    [Parameter(ParameterSetName = 'Jog')][switch]$Jog,
    [Parameter(ParameterSetName = 'Remote')][switch]$Remote,
    [Parameter(ParameterSetName = 'Web')][switch]$Web,
    [Parameter(ParameterSetName = 'Tune')][switch]$Tune
)

$ErrorActionPreference = 'Stop'
if (-not $ArmGcc) {
    $command = Get-Command arm-none-eabi-gcc -ErrorAction SilentlyContinue
    if ($command) {
        $ArmGcc = $command.Source
    } else {
        $cubeIde = Get-ChildItem -Path 'C:/ST/STM32CubeIDE_*/STM32CubeIDE/plugins' -Directory -ErrorAction SilentlyContinue
        $toolchain = $cubeIde | Get-ChildItem -Directory -Filter '*gnu-tools-for-stm32*' |
            Sort-Object Name -Descending | Select-Object -First 1
        if ($toolchain) {
            $ArmGcc = Join-Path $toolchain.FullName 'tools/bin/arm-none-eabi-gcc.exe'
        }
    }
}
if (-not $ArmGcc -or -not (Test-Path -LiteralPath $ArmGcc -PathType Leaf)) {
    throw 'Pass -ArmGcc with the full path to arm-none-eabi-gcc.exe.'
}
$ArmGcc = (Resolve-Path -LiteralPath $ArmGcc).Path
$toolBin = Split-Path -Parent $ArmGcc
$reference = (Resolve-Path -LiteralPath "$PSScriptRoot/../StandardRobotpp-master/StandardRobotpp-master").Path
$hal = Join-Path $reference 'Drivers/STM32F4xx_HAL_Driver'
$output = Join-Path $PSScriptRoot 'build'
$null = New-Item -ItemType Directory -Force -Path $output
$name = if ($Chassis) { 'm2006-chassis' } elseif ($Dr16) { 'dr16-monitor' } elseif ($Tune) { 'c620-tune' } elseif ($Web) { 'c620-web' } elseif ($Remote) { 'c620-remote' } elseif ($Jog) { 'c620-jog' } else { 'c620-feedback' }
$elf = Join-Path $output "$name.elf"
$hex = Join-Path $output "$name.hex"

$options = @(
    '-mcpu=cortex-m4', '-mthumb', '-std=c11', '-Og', '-g3', '-Wall', '-Wextra',
    '-ffunction-sections', '-fdata-sections', '-nostartfiles', '--specs=nosys.specs',
    '-DSTM32F407xx', '-DUSE_HAL_DRIVER',
    "-I$reference/Inc", "-I$hal/Inc", "-I$reference/Drivers/CMSIS/Include",
    "-I$reference/Drivers/CMSIS/Device/ST/STM32F4xx/Include",
    '-T', "$PSScriptRoot/stm32f407ig.ld", '-Wl,--gc-sections',
    '-o', $elf
)
$sources = @(
    "$PSScriptRoot/startup.S", "$PSScriptRoot/main.c", "$PSScriptRoot/feedback.c",
    "$reference/Src/can.c", "$reference/Src/system_stm32f4xx.c",
    "$hal/Src/stm32f4xx_hal.c", "$hal/Src/stm32f4xx_hal_can.c",
    "$hal/Src/stm32f4xx_hal_cortex.c", "$hal/Src/stm32f4xx_hal_gpio.c",
    "$hal/Src/stm32f4xx_hal_rcc.c"
)
if ($Chassis) {
    $options += '-DM2006_CHASSIS'
    $sources += "$PSScriptRoot/dr16_monitor.c", "$PSScriptRoot/chassis.c"
}
if ($Dr16) {
    $options += '-DDR16_MONITOR'
    $sources += "$PSScriptRoot/dr16_monitor.c"
}
if ($Jog) {
    $options += '-DC620_BENCH_JOG'
    $sources += "$PSScriptRoot/jog.c"
}
if ($Tune) { $options += '-DC620_TUNE' }
if ($Web -or $Tune) { $options += '-DC620_WEB_STATUS' }
if ($Remote -or $Web -or $Tune -or $Chassis) {
    $options += '-DC620_BENCH_REMOTE'
    $sources += "$PSScriptRoot/remote.c"
}

& $ArmGcc @options @sources
if ($LASTEXITCODE -ne 0) { throw 'ARM firmware build failed.' }
& (Join-Path $toolBin 'arm-none-eabi-objcopy.exe') -O ihex $elf $hex
if ($LASTEXITCODE -ne 0) { throw 'HEX conversion failed.' }
& (Join-Path $toolBin 'arm-none-eabi-size.exe') $elf
if ($LASTEXITCODE -ne 0) { throw 'Firmware size check failed.' }
