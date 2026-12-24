/* Host unit test for Source/usbd_audio_frames.h, the USB audio framing that
 * ProgramManager.cpp (usbd_tx_convert, usbd_rx_convert) and usbd_audio.cpp
 * (the IN packet lengths) use: make -C Test (builds with the sanitizers) */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
/* 16-bit USB samples from 24-bit codec samples, as most boards (ACDC, Genius,
 * Wizard) define them in hardware.h. Multiplying by 256 is the firmware's << 8
 * without UB on the host. */
#define AUDIO_INT32_TO_SAMPLE(x) ((int16_t)((x) >> 8))
#define AUDIO_SAMPLE_TO_INT32(x) ((int32_t)(x) * 256)
#include "usbd_audio_frames.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

/* codec sample for frame f, channel c: distinct per frame and channel, a multiple of 256 so 16 bits keep it */
static int32_t sample(size_t f, size_t c){
  return ((int32_t)((f * 8 + c) % 32000) - 16000) * 256;
}

static void sai_slots(){
  // ACDC before the fix: 8 TDM slots, all active, with AUDIO_CHANNELS 4 (#209)
  CHECK(sai_active_slots(0x0000FFFF, 8) == 8);
  // ACDC fixed: slots 0 to 3
  CHECK(sai_active_slots(0x0000000F, 8) == 4);
  // Noctua, Xibeca: 8 of 8
  CHECK(sai_active_slots(0x0000FFFF, 8) == 8);
  // a stereo SAI with every slot bit set: only the frame's 2 slots count
  CHECK(sai_active_slots(0x0000FFFF, 2) == 2);
  CHECK(sai_active_slots(0x00000005, 4) == 2);
  CHECK(sai_active_slots(0xFFFFFFFF, 32) == 32);
  CHECK(sai_active_slots(0, 8) == 0);
  static_assert(sai_active_slots(0x0000000F, 8) == 4, "constexpr");
}

/* What #209 looked like: 8-slot SAI frames read as 4-channel codec frames.
 * Each SAI frame becomes two codec frames, the second of them the unused
 * slots, and the frame rate doubles. */
static void tdm_frame_mismatch(){
  const size_t slots = 8, channels = 4, frames = 16;
  std::vector<int32_t> dma(frames * slots, 0);
  for(size_t f = 0; f < frames; f++)
    for(size_t c = 0; c < 4; c++) // the codec drives ADC slots 0 to 3; 4 to 7 stay 0
      dma[f * slots + c] = sample(f, c);
  size_t read_frames = dma.size() / channels;
  CHECK(read_frames == 2 * frames);
  size_t zero_frames = 0;
  for(size_t f = 0; f < read_frames; f++){
    bool zero = true;
    for(size_t c = 0; c < channels; c++)
      zero &= dma[f * channels + c] == 0;
    zero_frames += zero;
    CHECK(zero == (f % 2 == 1));
  }
  CHECK(zero_frames == frames);
  CHECK(sai_active_slots(0x0000FFFF, slots) != channels); // the start-up check catches it
}

/* TX, 4 codec channels to 4 USB channels: whole frames, in order, converted */
static void tx_frames_all_channels(){
  const size_t FRAME = 4;
  std::vector<int16_t> mem(48 * FRAME * 5); // ACDC: 5 packets
  CircularBuffer<int16_t> tx(mem.data(), mem.size());
  std::vector<int32_t> block(16 * FRAME);
  size_t f0 = 0;
  for(int b = 0; b < 3; b++){
    for(size_t f = 0; f < 16; f++)
      for(size_t c = 0; c < FRAME; c++)
        block[f * FRAME + c] = sample(f0 + f, c);
    size_t n = usbd_frames_to_tx<FRAME, FRAME>(tx, block.data(), 16);
    CHECK(n == 16);
    f0 += 16;
  }
  CHECK(tx.getReadCapacity() == 48 * FRAME);
  for(size_t f = 0; f < 48; f++)
    for(size_t c = 0; c < FRAME; c++)
      CHECK(tx.read() == AUDIO_INT32_TO_SAMPLE(sample(f, c)));
}

/* TX, 4 codec channels to 2 USB channels: the first two of each frame */
static void tx_frames_subset(){
  std::vector<int16_t> mem(48 * 2 * 5);
  CircularBuffer<int16_t> tx(mem.data(), mem.size());
  std::vector<int32_t> block(16 * 4);
  for(size_t f = 0; f < 16; f++)
    for(size_t c = 0; c < 4; c++)
      block[f * 4 + c] = sample(f, c);
  CHECK((usbd_frames_to_tx<4, 2>(tx, block.data(), 16)) == 16);
  CHECK(tx.getReadCapacity() == 32);
  for(size_t f = 0; f < 16; f++){
    CHECK(tx.read() == AUDIO_INT32_TO_SAMPLE(sample(f, 0)));
    CHECK(tx.read() == AUDIO_INT32_TO_SAMPLE(sample(f, 1)));
  }
}

/* TX overflow: only whole frames, the reserve kept free, and the heads stay
 * on frame boundaries over many wraps of a buffer that isn't a whole number
 * of blocks */
static void tx_overflow_whole_frames(){
  const size_t FRAME = 4;
  std::vector<int16_t> mem(37 * FRAME); // 37 frames: blocks of 16 wrap at every phase
  CircularBuffer<int16_t> tx(mem.data(), mem.size());
  std::vector<int32_t> block(16 * FRAME);
  size_t written = 0, consumed = 0;
  for(int round = 0; round < 500; round++){
    for(size_t f = 0; f < 16; f++)
      for(size_t c = 0; c < FRAME; c++)
        block[f * FRAME + c] = sample(written + f, c);
    size_t before = tx.getWriteCapacity();
    size_t n = usbd_frames_to_tx<FRAME, FRAME>(tx, block.data(), 16);
    CHECK(n <= 16);
    CHECK(tx.getWriteCapacity() >= FRAME || n == 0); // the reserve stays free
    CHECK(before - tx.getWriteCapacity() == n * FRAME);
    CHECK(tx.getReadCapacity() % FRAME == 0);
    written += n;
    // drain a varying, whole-frame amount: sometimes less than was written
    size_t drain = (round % 3 + 1) * 5;
    while(drain-- && tx.getReadCapacity() >= FRAME){
      for(size_t c = 0; c < FRAME; c++)
        CHECK(tx.read() == AUDIO_INT32_TO_SAMPLE(sample(consumed, c)));
      consumed++;
    }
  }
  CHECK(written > 1000);
}

/* RX, 4 USB channels: the frames, then silence for what the host hasn't sent */
static void rx_frames_and_underflow(){
  const size_t FRAME = 4;
  std::vector<int16_t> mem(48 * FRAME * 5);
  CircularBuffer<int16_t> rx(mem.data(), mem.size());
  for(size_t f = 0; f < 10; f++)
    for(size_t c = 0; c < FRAME; c++)
      rx.write(AUDIO_INT32_TO_SAMPLE(sample(f, c)));
  std::vector<int32_t> dst(16 * FRAME, 0x5a5a5a5a);
  size_t n = usbd_frames_from_rx<FRAME, FRAME>(rx, dst.data(), 16);
  CHECK(n == 10);
  for(size_t f = 0; f < 16; f++)
    for(size_t c = 0; c < FRAME; c++)
      CHECK(dst[f * FRAME + c] == (f < 10 ? sample(f, c) : 0));
  CHECK(rx.getReadCapacity() == 0);
}

/* RX, 2 USB channels into 4-channel frames: the first two replaced, the
 * others left; underflow is counted in frames, not samples */
static void rx_subset_and_underflow(){
  std::vector<int16_t> mem(48 * 2 * 5);
  CircularBuffer<int16_t> rx(mem.data(), mem.size());
  for(size_t f = 0; f < 12; f++)
    for(size_t c = 0; c < 2; c++)
      rx.write(AUDIO_INT32_TO_SAMPLE(sample(f, c)));
  std::vector<int32_t> dst(16 * 4);
  for(size_t i = 0; i < dst.size(); i++)
    dst[i] = 7;
  size_t n = usbd_frames_from_rx<4, 2>(rx, dst.data(), 16);
  CHECK(n == 12);
  for(size_t f = 0; f < 16; f++){
    for(size_t c = 0; c < 4; c++){
      int32_t want = f >= 12 ? 0 : c < 2 ? sample(f, c) : 7;
      CHECK(dst[f * 4 + c] == want);
    }
  }
}

/* RX with half a frame in the buffer (a short packet): only whole frames are
 * read, so the channels don't rotate once the rest arrives */
static void rx_partial_frame(){
  const size_t FRAME = 4;
  std::vector<int16_t> mem(64 * FRAME);
  CircularBuffer<int16_t> rx(mem.data(), mem.size());
  for(size_t f = 0; f < 3; f++)
    for(size_t c = 0; c < FRAME; c++)
      rx.write(AUDIO_INT32_TO_SAMPLE(sample(f, c)));
  rx.write(AUDIO_INT32_TO_SAMPLE(sample(3, 0))); // frame 3: two samples so far
  rx.write(AUDIO_INT32_TO_SAMPLE(sample(3, 1)));
  std::vector<int32_t> dst(4 * FRAME);
  CHECK((usbd_frames_from_rx<FRAME, FRAME>(rx, dst.data(), 4)) == 3);
  CHECK(rx.getReadCapacity() == 2);
  rx.write(AUDIO_INT32_TO_SAMPLE(sample(3, 2)));
  rx.write(AUDIO_INT32_TO_SAMPLE(sample(3, 3)));
  CHECK((usbd_frames_from_rx<FRAME, FRAME>(rx, dst.data(), 1)) == 1);
  for(size_t c = 0; c < FRAME; c++)
    CHECK(dst[c] == sample(3, c));
}

/* IN packet lengths at a fixed fill level */
static void tx_rate_decisions(){
  const size_t frame = 4, nominal = 48 * frame, size = 48 * frame * 5;
  const size_t target = UsbdTxRate::target(size, frame);
  CHECK(target == 480);
  UsbdTxRate r;
  r.start(size, frame);
  // within the adjustment wait: nominal, whatever the level
  for(int i = 0; i < UsbdTxRate::ADJUST_PACKETS; i++)
    CHECK(r.next(target, size, frame, nominal) == nominal);
  // at the target: nominal
  CHECK(r.next(target, size, frame, nominal) == nominal);
  // low for long enough: one frame less, then a wait
  UsbdTxRate low;
  low.start(size, frame);
  size_t len = 0;
  for(int i = 0; i < 200 && len != nominal - frame; i++)
    len = low.next(target - 20 * frame, size, frame, nominal);
  CHECK(len == nominal - frame);
  CHECK(low.next(target - 20 * frame, size, frame, nominal) == nominal);
  // high: one frame more
  UsbdTxRate high;
  high.start(size, frame);
  len = 0;
  for(int i = 0; i < 200 && len != nominal + frame; i++)
    len = high.next(target + 20 * frame, size, frame, nominal);
  CHECK(len == nominal + frame);
  // inside the deadband: never adjusts
  UsbdTxRate dead;
  dead.start(size, frame);
  for(int i = 0; i < 200; i++)
    CHECK(dead.next(target + 6 * frame, size, frame, nominal) == nominal);
  // nearly full: one frame more at once, even while waiting
  UsbdTxRate full;
  full.start(size, frame);
  CHECK(full.next(size - nominal + frame, size, frame, nominal) == nominal + frame);
  // underflow: what's there, in whole frames
  UsbdTxRate empty;
  empty.start(size, frame);
  CHECK(empty.next(10 * frame + 3, size, frame, nominal) == 10 * frame);
  CHECK(empty.underflow);
  CHECK(empty.next(target, size, frame, nominal) == nominal);
  CHECK(!empty.underflow);
}

/* The codec writing blocks at its own clock, USB reading a packet per ms of
 * the host's clock: every sample arrives once, in order, without overflow or
 * underflow once running, for clock offsets the steering can follow (up to
 * 1300 ppm: one frame per 16 packets) */
static void tx_stream(int block, double ppm){
  const size_t FRAME = 4, frame = FRAME, nominal = 48 * FRAME;
  const size_t packets = (2 * block + 47) / 48 + 4 > 5 ? (2 * block + 47) / 48 + 4 : 5; // usbd_audio.h
  std::vector<int16_t> mem(48 * FRAME * packets);
  CircularBuffer<int16_t> tx(mem.data(), mem.size());
  std::vector<int32_t> buf(block * FRAME);
  UsbdTxRate rate;
  const double codec_period = 1e6 / (48000.0 * (1 + ppm * 1e-6)); // us per frame
  double next_block = block * codec_period, next_packet = 1000;
  size_t produced = 0, dropped = 0, expect = 0, underflows = 0, packets_sent = 0;
  bool started = false, aligned = true, in_order = true;
  std::vector<int16_t> packet(nominal + frame);
  const double end = 60e6; // a minute
  while(next_packet < end){
    if(next_block <= next_packet){
      for(int f = 0; f < block; f++)
        for(size_t c = 0; c < FRAME; c++)
          buf[f * FRAME + c] = sample(produced + f, c);
      size_t n = usbd_frames_to_tx<FRAME, FRAME>(tx, buf.data(), block);
      if(started && n < (size_t)block)
        dropped += block - n;
      produced += block; // dropped frames still advance the codec
      next_block += block * codec_period;
    }else{
      size_t available = tx.getReadCapacity();
      if(!started){
        // as USBD_AUDIO_DataIn: start the average at the target
        rate.start(tx.getSize(), frame);
        started = true;
        expect = produced - available / FRAME; // the first frame the host gets
      }
      size_t len = rate.next(available, tx.getSize(), frame, nominal);
      aligned &= len % frame == 0;
      CHECK(len <= nominal + frame);
      if(rate.underflow && packets_sent > 100)
        underflows++;
      tx.read(packet.data(), len);
      for(size_t i = 0; i < len; i += FRAME){
        in_order &= packet[i] == AUDIO_INT32_TO_SAMPLE(sample(expect, 0)) && packet[i + 3] == AUDIO_INT32_TO_SAMPLE(sample(expect, 3));
        expect++;
      }
      packets_sent++;
      next_packet += 1000;
    }
  }
  CHECK(aligned);
  CHECK(in_order);
  CHECK(dropped == 0);
  CHECK(underflows == 0);
  if(dropped || underflows || !in_order)
    printf("  tx_stream block %d, %+g ppm: %zu dropped, %zu underflows, in order %d\n", block, ppm, dropped, underflows, in_order);
}

/* SOF interrupts to USB frames (#211): repeats in a frame count nothing,
 * missed SOFs count every frame, the 11-bit frame number wraps */
static void sof_frames(){
  UsbdSofFrames sof;
  CHECK(sof.elapsed(100) == 1); // first SOF
  CHECK(sof.elapsed(100) == 0); // repeat in the same frame
  CHECK(sof.elapsed(100) == 0);
  CHECK(sof.elapsed(101) == 1);
  CHECK(sof.elapsed(104) == 3); // two SOFs missed
  CHECK(sof.elapsed(2047 | 0x800) == 1943); // only the 11 bits count
  CHECK(sof.elapsed(0) == 1); // wrap
  CHECK(sof.elapsed(0) == 0);
  CHECK(sof.elapsed(1) == 1);

  // A feedback window as USBD_AUDIO_SOF counts it: 1000 frames with a repeat
  // in every other frame (the ACDC at its worst) still count 1000 frames.
  UsbdSofFrames w;
  uint32_t frames = 0, irqs = 0;
  for(uint32_t f = 2000; f < 3000; f++){
    frames += w.elapsed(f);
    irqs++;
    if(f & 1){
      frames += w.elapsed(f);
      irqs++;
    }
  }
  CHECK(irqs == 1500);
  CHECK(frames == 1000);
}

int main(){
  sai_slots();
  tdm_frame_mismatch();
  tx_frames_all_channels();
  tx_frames_subset();
  tx_overflow_whole_frames();
  rx_frames_and_underflow();
  rx_subset_and_underflow();
  rx_partial_frame();
  tx_rate_decisions();
  sof_frames();
  for(int block : {16, 32, 64})
    for(double ppm : {0.0, 200.0, -200.0, 1000.0, -1000.0})
      tx_stream(block, ppm);
  if(failures)
    printf("UsbAudioFramesTest: %d failures\n", failures);
  else
    printf("UsbAudioFramesTest: passed\n");
  return failures ? 1 : 0;
}
