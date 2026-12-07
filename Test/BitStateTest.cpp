/* Host unit test for Source/BitState.hpp: make -C Test (builds with -fsanitize=undefined) */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "BitState.hpp"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

static void bitstate32(){
  BitState32 b;
  CHECK(b.getState() == 0);
  CHECK(b.countLeadingZeros() == 32);
  CHECK(b.getFirstSetIndex() == -1);
  for(int i = 0; i < 32; ++i){
    BitState32 c;
    c.set(i);
    CHECK(c.get(i));
    CHECK(c.getState() == (1u << i));   // the full 32 bits
    CHECK(c.getFirstSetIndex() == i);
    c.clear(i);
    CHECK(c.getFirstSetIndex() == -1);
  }
}

static void bitstate32_drain(){
  // the loop in ProgramManager.cpp onProgramReady(): visit every set bit above 0, then stop
  const int bits[] = {1, 4, 9, 31};
  BitState32 b;
  for(int i : bits) b.set(i);
  uint32_t seen = 0;
  int bid = b.getFirstSetIndex(), n = 0;
  do{
    seen |= 1u << bid;
    b.clear(bid);
    bid = b.getFirstSetIndex();
  }while(bid > 0 && ++n < 64);
  CHECK(n < 64);                         // terminated
  CHECK(bid == -1);
  CHECK(seen == ((1u << 1) | (1u << 4) | (1u << 9) | (1u << 31)));
}

static void bitstate128(){
  BitState128 k;
  CHECK(k.countLeadingZeros() == 128);
  CHECK(k.getFirstEngagedKeyIndex() == -1);
  for(int i = 0; i < 128; ++i){
    BitState128 c;
    c.setEngaged(i);
    CHECK(c.isEngaged(i));
    CHECK(c.getFirstEngagedKeyIndex() == i);
  }
}

int main(){
  bitstate32();
  bitstate32_drain();
  bitstate128();
  printf("BitStateTest: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
  return failures ? 1 : 0;
}
