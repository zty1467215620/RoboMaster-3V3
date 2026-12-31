$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    $gcc=(Get-ChildItem 'C:/ST/STM32CubeIDE_*/STM32CubeIDE/plugins/*gnu-tools-for-stm32*/tools/bin/arm-none-eabi-gcc.exe' | Sort-Object FullName -Descending |Select-Object -First 1).FullName
    if(!$gcc){$gcc=(Get-Command arm-none-eabi-gcc).Source}
    $bin=Split-Path $gcc
    $ref='../../StandardRobotpp-master/StandardRobotpp-master'
    $hal="$ref/Drivers/STM32F4xx_HAL_Driver"
    $bench='../../C620Bench'
    $null=New-Item -ItemType Directory -Path build -Force
    $opts=@('-mcpu=cortex-m4','-mthumb','-std=c11','-Os','-g','-Wall','-Wextra','-ffunction-sections','-fdata-sections','-nostartfiles','--specs=nosys.specs','-DSTM32F407xx','-DUSE_HAL_DRIVER','-Isrc','-Iport',"-I$ref/Inc","-I$hal/Inc","-I$ref/Drivers/CMSIS/Include","-I$ref/Drivers/CMSIS/Device/ST/STM32F4xx/Include",'-T',"$bench/stm32f407ig.ld",'-Wl,--gc-sections')
    foreach($sym in 'monitor_poll','monitor_init','pack_dm','pack_lk','pack_dji','pack_lk_query','emergency','remote','dm_units'){
        $opts+="-Wl,-u,$sym"
    }
    $files=@('port/linkcheck.c',"$bench/startup.S","$ref/Src/system_stm32f4xx.c","$hal/Src/stm32f4xx_hal.c","$hal/Src/stm32f4xx_hal_can.c")
    $objects=@()
    foreach($unit in 'src/profiles','src/motor','src/robot','src/debug','port/monitor'){
        $obj="build/$(Split-Path $unit -Leaf).o"
        $compileFlags=$opts[0..($opts.IndexOf('-T')-1)]
        & $gcc @compileFlags -Werror -c "$unit.c" -o $obj
        if($LASTEXITCODE){throw "ARM object failed: $unit"}
        $objects+=$obj
    }
    & "$bin/arm-none-eabi-ar.exe" rcs build/librobot_f407.a @objects
    if($LASTEXITCODE){throw 'archive failed'}
    foreach($vehicle in 'sentry','heavy'){
        $elf="build/$vehicle-linkcheck.elf"
        & $gcc @opts "-D$($vehicle.ToUpper())" @files build/librobot_f407.a -o $elf
        if($LASTEXITCODE){throw "ARM build failed $vehicle"}
        & "$bin/arm-none-eabi-size.exe" $elf
        if($LASTEXITCODE){throw 'size failed'}
        $symbols=& "$bin/arm-none-eabi-nm.exe" $elf
        if($LASTEXITCODE -or ($symbols -match 'HAL_CAN_AddTxMessage') -or !($symbols -match ' T monitor_poll')){throw 'unexpected link result'}
    }
} finally {Pop-Location}
