# Compilation en ligne de commande (alternative a STM32CubeIDE, memes options).
#   make              -> build/balbot_lite.elf, .hex, .bin  (optimisation -Os, comme Release)
#   make OPT=-O0      -> comme la configuration Debug de CubeIDE
#   make flash        -> programme la carte avec STM32_Programmer_CLI (STM32CubeProgrammer)
# Il faut arm-none-eabi-gcc dans le PATH (fourni avec STM32CubeIDE, ou "brew install
# --cask gcc-arm-embedded" sur Mac).
OPT    ?= -Os
EXTRA  ?=
BUILD  ?= build
CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
MCU     = -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb
INCS    = -ICore/Inc -IApp/Inc -IDrivers/STM32L4xx_HAL_Driver/Inc -IDrivers/STM32L4xx_HAL_Driver/Inc/Legacy \
          -IDrivers/CMSIS/Device/ST/STM32L4xx/Include -IDrivers/CMSIS/Include \
          -IMiddlewares/FreeRTOS/include -IMiddlewares/FreeRTOS/portable/GCC/ARM_CM4F
CFLAGS  = $(MCU) -std=gnu11 -g3 -DUSE_HAL_DRIVER -DSTM32L4S5xx $(INCS) $(OPT) \
          -ffunction-sections -fdata-sections -Wall -fstack-usage --specs=nano.specs $(EXTRA)
SRCS    = $(wildcard Core/Src/*.c) $(wildcard App/Src/*.c) $(wildcard Drivers/STM32L4xx_HAL_Driver/Src/*.c) \
          $(wildcard Middlewares/FreeRTOS/*.c) Middlewares/FreeRTOS/portable/GCC/ARM_CM4F/port.c \
          Middlewares/FreeRTOS/portable/MemMang/heap_4.c
OBJS    = $(patsubst %.c,$(BUILD)/%.o,$(SRCS)) $(BUILD)/Core/Startup/startup_stm32l4s5vitx.o
LDFLAGS = $(MCU) -TSTM32L4S5VITX_FLASH.ld --specs=nosys.specs --specs=nano.specs -Wl,-Map=$(BUILD)/balbot_lite.map \
          -Wl,--gc-sections -static -Wl,--start-group -lc -lm -Wl,--end-group -Wl,--print-memory-usage

all: $(BUILD)/balbot_lite.bin $(BUILD)/balbot_lite.hex

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS) $< -o $@
$(BUILD)/Core/Startup/startup_stm32l4s5vitx.o: Core/Startup/startup_stm32l4s5vitx.s
	@mkdir -p $(dir $@)
	$(CC) -c $(MCU) -g3 -x assembler-with-cpp $< -o $@
$(BUILD)/balbot_lite.elf: $(OBJS) STM32L4S5VITX_FLASH.ld
	$(CC) $(OBJS) $(LDFLAGS) -o $@
	arm-none-eabi-size $@
$(BUILD)/balbot_lite.bin: $(BUILD)/balbot_lite.elf
	$(OBJCOPY) -O binary $< $@
$(BUILD)/balbot_lite.hex: $(BUILD)/balbot_lite.elf
	$(OBJCOPY) -O ihex $< $@

flash: $(BUILD)/balbot_lite.hex
	STM32_Programmer_CLI -c port=SWD -w $< -v -rst

clean:
	rm -rf $(BUILD) build_*

.PHONY: all flash clean
