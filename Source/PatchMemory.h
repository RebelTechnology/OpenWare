#ifndef __PATCH_MEMORY_H__
#define __PATCH_MEMORY_H__

#include <stdint.h>

/* Bytes from end up to limit, or 0 if end is not within [start, limit].
 * Checks the bounds before subtracting, so an end past limit can't wrap. */
static inline uint32_t getRemainingMemory(const uint8_t* end, const uint8_t* start, const uint8_t* limit){
  if(end < start || end > limit)
    return 0;
  return limit - end;
}

#endif /* __PATCH_MEMORY_H__ */
