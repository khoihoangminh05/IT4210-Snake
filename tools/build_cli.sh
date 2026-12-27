#!/bin/bash
# CLI build of IT4210-Snake with the CubeIDE toolchain (mirrors CubeIDE flags)
set -e
# usage: OPT=-Og tools/build_cli.sh   (needs STM32CubeIDE 2.0 installed in C:\ST)
PROJ=/mnt/d/LapTrinh/STM32/projects/IT4210-Snake
OPT=${OPT:--O0}
TB=/mnt/c/ST/STM32CubeIDE_2.0.0/STM32CubeIDE/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.13.3.rel1.win32_1.0.100.202509120712/tools
export GCC_EXEC_PREFIX="$(wslpath -m $TB)/lib/gcc/" WSLENV=GCC_EXEC_PREFIX
GCC="$TB/bin/arm-none-eabi-gcc.exe"
OUT=build_cli
cd $PROJ
rm -rf $OUT; mkdir -p $OUT
DEFS="-DDEBUG -DUSE_HAL_DRIVER -DSTM32F429xx -DHAL_LTDC_MODULE_ENABLED -DHAL_DMA2D_MODULE_ENABLED -DHAL_SDRAM_MODULE_ENABLED -DHAL_SPI_MODULE_ENABLED -DHAL_I2C_MODULE_ENABLED -DUSE_STM32F429I_DISCOVERY_REVD"
INCS="-ICore/Inc -IDrivers/STM32F4xx_HAL_Driver/Inc -IDrivers/STM32F4xx_HAL_Driver/Inc/Legacy -IMiddlewares/Third_Party/FreeRTOS/Source/include -IMiddlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2 -IMiddlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM4F -IDrivers/CMSIS/Device/ST/STM32F4xx/Include -IDrivers/CMSIS/Include -IApp/Inc -IDrivers/HAL_Extra/Inc -IDrivers/BSP/STM32F429I-Discovery -IUtilities/Fonts"
CF="-mcpu=cortex-m4 -std=gnu11 -g3 $DEFS $OPT -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter -fstack-usage --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb"
SRCS=$( (find Core App Drivers -name '*.c'; find Middlewares -name '*.c') | sort)
export GCC CF INCS OUT
echo "$SRCS" | xargs -P 12 -I{} bash -c 'o=$OUT/$(echo {} | tr / _ | sed "s/\.c$/.o/"); "$GCC" $CF $INCS -c {} -o $o 2>&1 | grep -v "^$" | sed "s|^|{}: |" ; test -f $o || echo "FAILED {}"' > $OUT/compile.log
"$GCC" -mcpu=cortex-m4 -g3 -DDEBUG -c -x assembler-with-cpp --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb Core/Startup/startup_stm32f429zitx.s -o $OUT/startup.o
cd $OUT
"$GCC" *.o -mcpu=cortex-m4 -T../STM32F429ZITX_FLASH.ld --specs=nosys.specs -Wl,-Map=snake.map -Wl,--gc-sections -static --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -Wl,--start-group -lc -lm -Wl,--end-group -o snake.elf 2>&1 | tee link.log
"$TB/bin/arm-none-eabi-size.exe" snake.elf
