// Native tests for OwlPedal/Inc/KnobPickup.h.
// Build and run: make -C Test
#include <cstdio>
#include <initializer_list>
#include "../OwlPedal/Inc/KnobPickup.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while(0)

static int gain(int knob){ return (knob >> 6) + 63; } // as in OwlPedal.cpp

int main(){
  KnobPickup knob(512, 32);

  // a knob that isn't turned never takes over, wherever it stands
  for(int at: {0, 1000, 2240, 4095}){
    knob.reset();
    for(int i=0; i<1000; ++i)
      CHECK(!knob.update(at + (i % 9) - 4)); // with ADC noise
  }

  // it takes over once it has been turned far enough
  knob.reset();
  CHECK(!knob.update(1000));
  CHECK(!knob.update(1511));
  CHECK(knob.update(1512));

  // then noise at the edge of a gain step (2240 = 35*64) changes nothing
  CHECK(knob.update(2240));
  for(int i=0; i<1000; ++i)
    CHECK(!knob.update(2240 + (i % 9) - 4));

  // and both ends give the full range, however slowly the knob is turned
  int value = 0;
  for(int i=2240; i<=4095; ++i)
    if(knob.update(i))
      value = gain(i);
  CHECK(value == 126);
  for(int i=4095; i>=0; --i)
    if(knob.update(i))
      value = gain(i);
  CHECK(value == 63);

  // reset: the next position is the new reference
  knob.reset();
  CHECK(!knob.update(3000));
  CHECK(!knob.update(3100));

  if(failures == 0)
    printf("KnobPickupTest: passed\n");
  return failures != 0;
}
