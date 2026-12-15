/* Host test stand-in for a board with SPI NOR flash storage and internal
 * flash storage (as the F4 boards with SPI flash: Lich, Witch, Magus,
 * Alchemist), as used by StorageInternalTest. The internal flash part is
 * configured but left empty: the test writes NOR resources only. */
#ifndef __HARDWARE_H
#define __HARDWARE_H
#define USE_SPI_FLASH
#define USE_BOOTLOADER_MODE /* no FreeRTOS on the host */
#define USE_EXTERNAL_RAM
typedef struct { int unused; } SPI_HandleTypeDef;
extern char* test_extram;
extern char* test_extram_size;
#define _EXTRAM (*test_extram)
#define _EXTRAM_SIZE (*test_extram_size)
extern char* test_patchram;
extern char* test_patchram_size;
#define _PATCHRAM (*test_patchram)
#define _PATCHRAM_SIZE (*test_patchram_size)
/* the internal flash storage area: the test points these at a host array */
extern char* test_flash_begin;
extern char* test_flash_end;
#define _FLASH_STORAGE_BEGIN (*test_flash_begin)
#define _FLASH_STORAGE_END (*test_flash_end)
#endif
