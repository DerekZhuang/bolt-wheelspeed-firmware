# Command-line build for the wheel speed board (STM32C092FBP6).
# Needs arm-none-eabi-gcc on the PATH (STM32CubeIDE ships one, or install
# gcc-arm-none-eabi). STM32CubeIDE users can ignore this file.
#
#   make            build build/WheelSpeedBoard.elf/.hex/.bin
#   make clean
#   make flash      program over SWD with STM32_Programmer_CLI (ST-LINK)

TARGET   := WheelSpeedBoard
BUILD    := build

PREFIX   ?= arm-none-eabi-
CC       := $(PREFIX)gcc
OBJCOPY  := $(PREFIX)objcopy
SIZE     := $(PREFIX)size

HAL      := Drivers/STM32C0xx_HAL_Driver/Src

APP_SRC := \
  Core/Src/main.c \
  Core/Src/wheel_speed.c \
  Core/Src/can_msgs.c \
  Core/Src/stm32c0xx_it.c \
  Core/Src/stm32c0xx_hal_msp.c

SYS_SRC := \
  Core/Src/system_stm32c0xx.c \
  STM32CubeIDE/Application/User/Core/syscalls.c \
  STM32CubeIDE/Application/User/Core/sysmem.c \
  $(HAL)/stm32c0xx_hal.c \
  $(HAL)/stm32c0xx_hal_cortex.c \
  $(HAL)/stm32c0xx_hal_rcc.c \
  $(HAL)/stm32c0xx_hal_rcc_ex.c \
  $(HAL)/stm32c0xx_hal_gpio.c \
  $(HAL)/stm32c0xx_hal_flash.c \
  $(HAL)/stm32c0xx_hal_flash_ex.c \
  $(HAL)/stm32c0xx_hal_pwr.c \
  $(HAL)/stm32c0xx_hal_pwr_ex.c \
  $(HAL)/stm32c0xx_hal_dma.c \
  $(HAL)/stm32c0xx_hal_dma_ex.c \
  $(HAL)/stm32c0xx_hal_exti.c \
  $(HAL)/stm32c0xx_hal_tim.c \
  $(HAL)/stm32c0xx_hal_tim_ex.c \
  $(HAL)/stm32c0xx_hal_fdcan.c \
  $(HAL)/stm32c0xx_hal_iwdg.c

ASM_SRC := STM32CubeIDE/Application/User/Startup/startup_stm32c092fbpx.s
LDSCRIPT := STM32CubeIDE/STM32C092FBPX_FLASH.ld

MCU      := -mcpu=cortex-m0plus -mthumb -mfloat-abi=soft
DEFS     := -DUSE_HAL_DRIVER -DSTM32C092xx
INCS     := -ICore/Inc \
            -IDrivers/STM32C0xx_HAL_Driver/Inc \
            -IDrivers/STM32C0xx_HAL_Driver/Inc/Legacy \
            -IDrivers/CMSIS/Device/ST/STM32C0xx/Include \
            -IDrivers/CMSIS/Include

OPT      ?= -Os
CFLAGS   := $(MCU) $(DEFS) $(INCS) $(OPT) -g3 -std=gnu11 \
            -ffunction-sections -fdata-sections -fstack-usage -Wall -MMD -MP
# Our own files get the strict warning set; ST's files are left as shipped.
APP_WARN := -Wextra -Wshadow -Wconversion -Wno-sign-conversion -Werror
LDFLAGS  := $(MCU) -T$(LDSCRIPT) --specs=nano.specs --specs=nosys.specs \
            -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map -Wl,--print-memory-usage \
            -Wl,--no-warn-rwx-segments

APP_OBJ  := $(APP_SRC:%.c=$(BUILD)/%.o)
SYS_OBJ  := $(SYS_SRC:%.c=$(BUILD)/%.o)
ASM_OBJ  := $(ASM_SRC:%.s=$(BUILD)/%.o)
OBJ      := $(APP_OBJ) $(SYS_OBJ) $(ASM_OBJ)

all: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).hex $(BUILD)/$(TARGET).bin
	@$(SIZE) $(BUILD)/$(TARGET).elf

$(APP_OBJ): $(BUILD)/%.o: %.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(APP_WARN) -c $< -o $@

$(SYS_OBJ): $(BUILD)/%.o: %.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(ASM_OBJ): $(BUILD)/%.o: %.s Makefile
	@mkdir -p $(dir $@)
	$(CC) $(MCU) -g3 -x assembler-with-cpp -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJ) $(LDSCRIPT)
	$(CC) $(OBJ) $(LDFLAGS) -o $@

$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary -S $< $@

flash: $(BUILD)/$(TARGET).elf
	STM32_Programmer_CLI -c port=SWD mode=UR -w $< -v -rst

clean:
	rm -rf $(BUILD)

-include $(OBJ:.o=.d)

.PHONY: all clean flash
