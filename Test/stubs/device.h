/* Host test stand-in for Source/device.h: only what FirmwareLoader.hpp uses */
#ifndef __DEVICE_H__
#define __DEVICE_H__
#include <stdint.h>
#include <stddef.h>
#define USE_BOOTLOADER_MODE /* no Owl operation modes on the host */
#define NO_EXTERNAL_RAM
#define MAX_SYSEX_PAYLOAD_SIZE (1 * 1024 * 1024)
#define MAX_SYSEX_PROGRAM_SIZE (144 * 1024)
#define MAX_NUMBER_OF_PATCHES 40
/* The load buffer: the test sets these to a host array and its size */
extern uint8_t* test_patchram;
extern uint8_t* test_patchram_size;
#define _PATCHRAM (*test_patchram)
#define _PATCHRAM_SIZE (*test_patchram_size)
#endif
