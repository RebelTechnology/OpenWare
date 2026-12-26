/* Host test stand-in for a board with SPI NOR flash, as used by FlashSpiTest:
 * the HAL calls and core registers that flash-spi.c uses. The test
 * implements the HAL calls with a simulated flash chip. */
#ifndef __HARDWARE_H
#define __HARDWARE_H
#include <stdint.h>
#include <stddef.h>
#define USE_SPI_FLASH
#define USE_BOOTLOADER_MODE /* no FreeRTOS on the host */
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int unused; } SPI_HandleTypeDef;
typedef struct { int unused; } GPIO_TypeDef;
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;
extern GPIO_TypeDef test_gpio;
#define FLASH_nCS_GPIO_Port  (&test_gpio)
#define FLASH_HOLD_GPIO_Port (&test_gpio)
#define FLASH_WP_GPIO_Port   (&test_gpio)
#define FLASH_nCS_Pin  1
#define FLASH_HOLD_Pin 2
#define FLASH_WP_Pin   4
void HAL_GPIO_WritePin(GPIO_TypeDef* port, uint16_t pin, GPIO_PinState state);
int HAL_SPI_Transmit(SPI_HandleTypeDef* hspi, uint8_t* data, uint16_t size, uint32_t timeout);
int HAL_SPI_Receive(SPI_HandleTypeDef* hspi, uint8_t* data, uint16_t size, uint32_t timeout);
/* The cycle counter that flash-spi.c times out with */
#define __CORTEX_M 4
typedef struct { volatile uint32_t DEMCR; } CoreDebug_Type;
typedef struct { volatile uint32_t CTRL, CYCCNT; } DWT_Type;
extern CoreDebug_Type test_coredebug;
extern DWT_Type test_dwt;
extern uint32_t SystemCoreClock;
#define CoreDebug (&test_coredebug)
#define DWT (&test_dwt)
#define CoreDebug_DEMCR_TRCENA_Msk 1
#define DWT_CTRL_CYCCNTENA_Msk 1
#ifdef __cplusplus
}
#endif
#endif
