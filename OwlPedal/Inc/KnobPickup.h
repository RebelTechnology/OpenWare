#ifndef __KnobPickup_H__
#define __KnobPickup_H__

#include <stdint.h>
#include <stdlib.h>

/**
 * A knob that controls a setting only once it has been turned.
 * The position on the first update after reset() is the reference. The knob
 * takes over when it is `pickup` away from it. From then on it follows
 * movements of at least `step`, so that ADC noise changes nothing.
 */
class KnobPickup {
private:
  const int16_t pickup;
  const int16_t step;
  int16_t position = 0;
  enum : uint8_t { RESET, WAITING, FOLLOWING } state = RESET;
public:
  constexpr KnobPickup(int16_t pickup, int16_t step) : pickup(pickup), step(step) {}
  void reset(){
    state = RESET;
  }
  /** returns true if the knob has been turned, and the setting should be updated */
  bool update(int16_t value){
    if(state == RESET){
      position = value;
      state = WAITING;
      return false;
    }
    if(abs(value - position) < (state == WAITING ? pickup : step))
      return false;
    position = value;
    state = FOLLOWING;
    return true;
  }
};

#endif /* __KnobPickup_H__ */
