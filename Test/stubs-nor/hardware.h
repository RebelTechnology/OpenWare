/* Host test stand-in for a board with SPI NOR flash storage and no internal
 * flash storage, as used by StorageTest. */
#ifndef __HARDWARE_H
#define __HARDWARE_H
#define USE_SPI_FLASH
#define NO_INTERNAL_FLASH
#define USE_BOOTLOADER_MODE /* no FreeRTOS on the host */
#define USE_EXTERNAL_RAM
typedef struct { int unused; } SPI_HandleTypeDef;
/* The defrag staging RAM: the test points these at a host array and its size */
extern char* test_extram;
extern char* test_extram_size;
#define _EXTRAM (*test_extram)
#define _EXTRAM_SIZE (*test_extram_size)
extern char* test_patchram;
extern char* test_patchram_size;
#define _PATCHRAM (*test_patchram)
#define _PATCHRAM_SIZE (*test_patchram_size)
#endif
