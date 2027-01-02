$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
 $gcc=(Get-ChildItem 'C:/ST/STM32CubeIDE_*/STM32CubeIDE/plugins/*gnu-tools-for-stm32*/tools/bin/arm-none-eabi-gcc.exe' -ErrorAction SilentlyContinue|Select-Object -Last 1).FullName
 if(!$gcc){$gcc=(Get-Command arm-none-eabi-gcc).Source}
 $bin=Split-Path $gcc
 $null=New-Item -ItemType Directory build -Force
 $cmsis='../03_双车共用技术资料/StandardRobotpp-master/StandardRobotpp-master/Drivers/CMSIS'
 & $gcc -mcpu=cortex-m4 -mthumb -std=c11 -Os -ffunction-sections -fdata-sections -Wall -Wextra -Werror -nostartfiles --specs=nosys.specs "-I$cmsis/Include" "-I$cmsis/Device/ST/STM32F4xx/Include" firmware/startup.S firmware/main.c firmware/imu.c firmware/spi.c firmware/report.c -T firmware/board.ld '-Wl,--gc-sections' -o build/sentry.elf
 if($LASTEXITCODE){throw 'ARM failed'}
 & "$bin/arm-none-eabi-size.exe" build/sentry.elf
 if($LASTEXITCODE){throw 'ELF failed'}
} finally {Pop-Location}
