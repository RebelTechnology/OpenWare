#include "main.h"
#include "stm32h7xx_hal.h"
#include "hardware_ids.h"

#define USE_BOOTLOADER_MODE
#define USBD_PRODUCT_STRING_FSHS OWL_PLATFORM_NAME "-BOOT"

#define AUDIO_BITS_PER_SAMPLE       16
#define NO_INTERNAL_FLASH

#if defined OWL_GENIUS
  #define HARDWARE_VERSION    "OWL Genius Boot"
  #define HARDWARE_ID         GENIUS_HARDWARE
  #define APPLICATION_ADDRESS 0x08020000
  #define USE_BOOT1_PIN // SW_A (Button 1): PC10
  #define BOOT1_Pin GPIO_PIN_10
  #define BOOT1_GPIO_Port GPIOC
  #define USE_SPI_FLASH
  #define SPI_FLASH_HANDLE             hspi5
  #define SPI_FLASH_INIT()             MX_SPI5_Init()
#elif defined OWL_LICH
  #define HARDWARE_VERSION    "OWL Lich3 Boot"
  #define HARDWARE_ID         LICH_HARDWARE
  #define APPLICATION_ADDRESS 0x08020000
  #define USE_BOOT1_PIN
  #define BOOT1_GPIO_Port GPIOC
  #define BOOT1_Pin  GPIO_PIN_10
  #define USE_LED
  #define LED1_Pin GPIO_PIN_7
  #define LED1_GPIO_Port GPIOF
  #define LED2_Pin GPIO_PIN_8
  #define LED2_GPIO_Port GPIOF
  #define USE_SPI_FLASH
  #define SPI_FLASH_HANDLE             hspi1
  #define SPI_FLASH_INIT()             MX_SPI1_Init()
#elif defined OWL_MAGUS
  #define HARDWARE_VERSION    "OWL Magus3 Boot"
  #define HARDWARE_ID         MAGUS_HARDWARE
  #define APPLICATION_ADDRESS 0x08020000
  #define USE_SPI_FLASH
  #define SPI_FLASH_INIT()             MX_SPI1_Init() /* SPI_FLASH_HANDLE defaults to hspi1 */
#elif defined OWL_XIBECA
  #define HARDWARE_VERSION    "OWL Xibeca Boot"
  #define HARDWARE_ID         XIBECA_HARDWARE
  #define APPLICATION_ADDRESS 0x08020000
  #define USE_DFU_BOOTLOADER
  #define USE_QSPI_FLASH
#else
  #error Invalid configuration
#endif

#if defined OWL_LICH || defined OWL_MAGUS
  /* main.h is generated for Genius (flash on SPI5, PF6 nCS, PF10 HOLD, PC13 WP).
   * Lich3 and Magus3 wire the flash to SPI1: PA6 MISO, PA7 MOSI, PB3 SCK (AF5),
   * PC5 nCS, PC4 HOLD, PB0 WP. main.c sets up the SPI1 clock and these pins
   * (SPI1_Flash_MspInit), because HAL_SPI_MspInit only knows SPI5.
   * With these pins, the generated MX_GPIO_Init sets PF4 and PF5 as outputs
   * (nCS and HOLD on its hard-coded GPIOF); they are FMC A4/A5 on both boards,
   * and MX_FMC_Init switches them back before the SDRAM is used. */
  #define USE_SPI1_FLASH_PINS
  #undef FLASH_nCS_Pin
  #undef FLASH_nCS_GPIO_Port
  #undef FLASH_HOLD_Pin
  #undef FLASH_HOLD_GPIO_Port
  #undef FLASH_WP_Pin
  #undef FLASH_WP_GPIO_Port
  #define FLASH_nCS_Pin                GPIO_PIN_5
  #define FLASH_nCS_GPIO_Port          GPIOC
  #define FLASH_HOLD_Pin               GPIO_PIN_4
  #define FLASH_HOLD_GPIO_Port         GPIOC
  #define FLASH_WP_Pin                 GPIO_PIN_0
  #define FLASH_WP_GPIO_Port           GPIOB
#endif
