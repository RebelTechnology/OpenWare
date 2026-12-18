# Library path
LIBROOT=$(OPENWARE)/Libraries/Drivers/

# Build path
BUILD=$(BUILDROOT)/Build

# Tool path
OPENOCD ?= openocd -f $(OPENWARE)/Hardware/openocd_f0.cfg

# Code Paths
DRIVERS=$(LIBROOT)/STM32F0xx_HAL_Driver
CMSIS_DEVICE=$(LIBROOT)/CMSIS/Device/ST/STM32F0xx
CMSIS_CORE=$(LIBROOT)/CMSIS/Core/Include
DSPLIB=$(LIBROOT)/CMSIS/DSP_Lib/Source
FREERTOS_DIR=$(OPENWARE)/Libraries/Middlewares/Third_Party/FreeRTOS/Source

INC_FLAGS = -I$(CMSIS_CORE) -I$(CMSIS_DEVICE)/Include -I$(DRIVERS)/Inc 
INC_FLAGS += -I$(OPENWARE)/Source -I$(BUILDROOT)/Inc
INC_FLAGS += -I$(USB_HOST_FILE)/Core/Inc
INC_FLAGS += -I$(USB_DEVICE_FILE)/Core/Inc
INC_FLAGS += -I$(USB_HOST_FILE)/Class/CDC/Inc -I$(USB_HOST_FILE)/Class/AUDIO/Inc
INC_FLAGS += -I$(USB_DEVICE_FILE)/Class/CDC/Inc -I$(USB_DEVICE_FILE)/Class/AUDIO/Inc
INC_FLAGS += -I$(USB_OTG_FILE)/inc
INC_FLAGS += -I$(FREERTOS_DIR)/include
INC_FLAGS += -I$(FREERTOS_DIR)/portable/GCC/ARM_CM4F/
INC_FLAGS += -I$(FREERTOS_DIR)/CMSIS_RTOS

CPPFLAGS += -mtune=cortex-m0
CFLAGS += $(ARCH_FLAGS) $(INC_FLAGS) $(DEF_FLAGS)
CXXFLAGS += $(ARCH_FLAGS) $(INC_FLAGS) $(DEF_FLAGS)
LDFLAGS += -T$(LDSCRIPT) $(ARCH_FLAGS)

include $(OPENWARE)/Hardware/f0-libs.mk
include $(OPENWARE)/Hardware/common.mk
