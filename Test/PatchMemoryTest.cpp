/* Host unit test for Source/PatchMemory.h: make -C Test */
#include <cstdio>
#include "PatchMemory.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

int main(){
  static uint8_t ram[1024];
  uint8_t* start = ram + 256;
  uint8_t* limit = ram + 768; // patch RAM is [start, limit)
  CHECK(getRemainingMemory(start, start, limit) == 512);
  CHECK(getRemainingMemory(start + 100, start, limit) == 412);
  CHECK(getRemainingMemory(limit, start, limit) == 0);
  // #145: a stack base past the end of patch RAM must not wrap to ~4 GiB
  CHECK(getRemainingMemory(limit + 1, start, limit) == 0);
  CHECK(getRemainingMemory(limit + 200, start, limit) == 0);
  // a stack base before patch RAM (stack not linked to patch RAM)
  CHECK(getRemainingMemory(start - 1, start, limit) == 0);
  CHECK(getRemainingMemory(ram, start, limit) == 0);
  printf("PatchMemoryTest: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}
