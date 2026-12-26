// Native tests for flash_init() in flash-spi.c, on a simulated SPI NOR chip.
// Build and run: make -C Test
#include <cstdio>
#include <cstdint>
#include <initializer_list>
#include "hardware.h"
#include "flash.h"

GPIO_TypeDef test_gpio;
CoreDebug_Type test_coredebug;
DWT_Type test_dwt;
uint32_t SystemCoreClock = 1000; // 1 cycle a ms

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while(0)

struct Chip {
  uint8_t status = 0;
  uint32_t id = 0x176001; // S25FL064L, first byte sent in the low byte
  uint32_t busy_ms = 0;   // time until the write in progress bit clears
  int floating = -1;      // no chip: every byte reads as this
} chip;

static bool selected = false;
static uint8_t command;
static uint32_t tickles;

extern "C" {
  void device_watchdog_tickle(){ tickles++; }
  void HAL_GPIO_WritePin(GPIO_TypeDef*, uint16_t pin, GPIO_PinState state){
    if(pin == FLASH_nCS_Pin)
      selected = state == GPIO_PIN_RESET;
  }
  int HAL_SPI_Transmit(SPI_HandleTypeDef*, uint8_t* data, uint16_t size, uint32_t){
    if(selected && size)
      command = data[0];
    return 0;
  }
  int HAL_SPI_Receive(SPI_HandleTypeDef*, uint8_t* data, uint16_t size, uint32_t){
    test_dwt.CYCCNT++; // each read takes 1 ms
    if(chip.busy_ms && --chip.busy_ms == 0)
      chip.status &= ~1;
    for(uint16_t i=0; i<size; ++i){
      if(chip.floating >= 0 || !selected)
	data[i] = chip.floating;
      else if(command == 0x05)
	data[i] = chip.status;
      else if(command == 0x9f)
	data[i] = i < 3 ? chip.id >> (8*i) : 0;
    }
    return 0;
  }
}

static int init(Chip c){
  chip = c;
  tickles = 0;
  static SPI_HandleTypeDef hspi;
  return flash_init(&hspi);
}

int main(){
  Chip c;
  CHECK(init(c) == 0);

  // bits that don't stop the chip from working: write enable latch, block
  // protect, top/bottom, sector, status register protect
  for(uint8_t status: {0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0xfc}){
    c.status = status;
    CHECK(init(c) == 0);
  }

  // busy with an erase that a reset left running
  c.status = 0x03;
  c.busy_ms = 2000;
  CHECK(init(c) == 0);
  CHECK(chip.busy_ms == 0);
  CHECK(tickles > 0); // the watchdog is fed while it waits

  // busy for good
  c.busy_ms = 0;
  CHECK(init(c) != 0);

  // no chip
  c = Chip();
  c.floating = 0xff;
  const uint32_t before = test_dwt.CYCCNT;
  CHECK(init(c) != 0);
  CHECK(test_dwt.CYCCNT - before < 10); // found out without a long wait
  c.floating = 0x00;
  CHECK(init(c) != 0);

  if(failures == 0)
    printf("FlashSpiTest passed\n");
  return failures != 0;
}
