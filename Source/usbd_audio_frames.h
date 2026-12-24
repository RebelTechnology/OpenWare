#ifndef __USBD_AUDIO_FRAMES_H
#define __USBD_AUDIO_FRAMES_H

/* USB audio framing, independent of the board, so that the host tests
 * (Test/UsbAudioFramesTest.cpp) build it as the firmware does.
 *
 * The codec side is interleaved int32 frames of FRAME samples (AUDIO_CHANNELS).
 * The USB side is a CircularBuffer<T> holding the first CHANNELS samples of
 * each frame (USBD_AUDIO_TX_CHANNELS or USBD_AUDIO_RX_CHANNELS), converted by
 * AUDIO_INT32_TO_SAMPLE() and AUDIO_SAMPLE_TO_INT32() from hardware.h (the
 * test defines its own). Every read and write moves whole frames,
 * so the buffer's heads stay on frame boundaries and the channels can't
 * rotate. */

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "CircularBuffer.h"

/* The number of SAI slots that carry data: the bits of SlotActive below
 * SlotNumber. The codec frame is AUDIO_CHANNELS samples, so a TDM codec must
 * have exactly that many active slots, or every SAI frame is read as more
 * than one codec frame. */
constexpr uint32_t sai_active_slots(uint32_t slot_active, uint32_t slot_number){
  uint32_t mask = slot_number >= 32 ? 0xffffffffu : ((1u << slot_number) - 1u);
  uint32_t bits = slot_active & mask;
  uint32_t count = 0;
  while(bits){
    count += bits & 1u;
    bits >>= 1;
  }
  return count;
}

/* USB frames since the previous SOF interrupt, from the 11-bit frame number
 * (OTG_DSTS.FNSOF). The OTG core can raise the SOF interrupt more than once
 * in a frame: a repeat gives 0. A missed SOF gives more than 1. The first
 * call gives 1. */
struct UsbdSofFrames {
  static constexpr uint32_t NONE = 0xffffffffu;
  uint32_t last = NONE;
  uint32_t elapsed(uint32_t fn){
    fn &= 0x7ffu;
    if(fn == last)
      return 0;
    const uint32_t frames = last == NONE ? 1 : ((fn - last) & 0x7ffu);
    last = fn;
    return frames;
  }
};

/* The frame copies need the sample conversions from hardware.h (the test
 * defines its own). Builds without USB audio samples, such as the
 * bootloaders, include this header for the rest only. */
#if defined(AUDIO_INT32_TO_SAMPLE) && defined(AUDIO_SAMPLE_TO_INT32)

/* Codec frames to the TX (to host) buffer, keeping at least `reserve` samples
 * free so that the write head can't catch up with the read head. Writes as
 * many whole frames as fit and returns how many. */
template<size_t FRAME, size_t CHANNELS, typename T>
size_t usbd_frames_to_tx(CircularBuffer<T>& tx, const int32_t* src, size_t frames, size_t reserve = CHANNELS){
  static_assert(CHANNELS > 0 && CHANNELS <= FRAME, "USB channels must fit in the codec frame");
  size_t space = tx.getWriteCapacity();
  size_t room = space > reserve ? (space - reserve) / CHANNELS : 0;
  if(frames > room)
    frames = room;
  for(size_t f = 0; f < frames; f++){
    for(size_t ch = 0; ch < CHANNELS; ch++)
      tx.write(AUDIO_INT32_TO_SAMPLE(src[ch]));
    src += FRAME;
  }
  return frames;
}

/* RX (from host) buffer to codec frames: the first CHANNELS samples of each
 * frame are replaced, the others are left as they are. Reads only whole
 * frames; frames the buffer doesn't have yet are silent (all FRAME samples
 * zero). Returns the number of frames read. */
template<size_t FRAME, size_t CHANNELS, typename T>
size_t usbd_frames_from_rx(CircularBuffer<T>& rx, int32_t* dst, size_t frames){
  static_assert(CHANNELS > 0 && CHANNELS <= FRAME, "USB channels must fit in the codec frame");
  size_t available = rx.getReadCapacity() / CHANNELS;
  size_t count = frames < available ? frames : available;
  for(size_t f = 0; f < count; f++){
    for(size_t ch = 0; ch < CHANNELS; ch++)
      dst[ch] = AUDIO_SAMPLE_TO_INT32(rx.read());
    dst += FRAME;
  }
  if(count < frames)
    memset(dst, 0, (frames - count) * FRAME * sizeof(int32_t));
  return count;
}

#endif /* AUDIO_INT32_TO_SAMPLE && AUDIO_SAMPLE_TO_INT32 */

/* The length of each IN (to host) packet. The audio task writes a whole codec
 * block at a time and USB reads a packet per ms, so the buffer's fill level is
 * a sawtooth one block high. Steer on its average, kept at half the buffer,
 * by sending one frame more or less than nominal, at most once per
 * ADJUST_PACKETS packets; when the buffer is nearly full, send one frame more
 * at once. Lengths are in samples and always whole frames. */
struct UsbdTxRate {
  static constexpr size_t LEVEL_SHIFT = 4;    // average over about 16 packets
  static constexpr uint8_t ADJUST_PACKETS = 16; // at most one adjustment every 16 ms (1300 ppm)
  static constexpr size_t DEADBAND = 8;       // frames either side of the target
  size_t level = 0; // exponential average of the fill level, in samples << LEVEL_SHIFT
  uint8_t wait = 0; // packets until the next adjustment
  bool underflow = false; // the last packet was short: the buffer ran out

  static constexpr size_t target(size_t size, size_t frame){
    return (size / 2 / frame) * frame;
  }

  void start(size_t size, size_t frame){
    level = target(size, frame) << LEVEL_SHIFT;
    wait = ADJUST_PACKETS;
  }

  /* `available` samples in a buffer of `size`: the samples to send now. Less
   * than `nominal` if the buffer doesn't have enough (an underflow). */
  size_t next(size_t available, size_t size, size_t frame, size_t nominal){
    const size_t goal = target(size, frame);
    level += available - (level >> LEVEL_SHIFT);
    size_t len = nominal;
    if(size - available < nominal){
      len += frame;
      wait = ADJUST_PACKETS;
    }else if(wait){
      wait--;
    }else{
      size_t average = level >> LEVEL_SHIFT;
      if(average + DEADBAND * frame < goal){
        // the codec is slower than the host: send one frame less
        len -= frame;
        wait = ADJUST_PACKETS;
      }else if(average > goal + DEADBAND * frame){
        // the codec is faster than the host: send one frame more
        len += frame;
        wait = ADJUST_PACKETS;
      }
    }
    available = (available / frame) * frame;
    underflow = available < len;
    return underflow ? available : len;
  }
};

#endif /* __USBD_AUDIO_FRAMES_H */
