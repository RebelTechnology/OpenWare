/* Host unit test for Source/MidiStreamReader.cpp: make -C Test */
#include <cstdint>
#include <cstdio>
#include <vector>
#include "MidiStreamReader.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

extern "C" void error(int8_t, const char*){} // used by earlier versions of the reader

typedef std::vector<uint32_t> Packets;

static uint32_t pkt(uint8_t cin, uint8_t a, uint8_t b = 0, uint8_t c = 0){
  return MidiMessage(0x40 | cin, a, b, c).packed; // cable 4
}

static Packets parse(std::vector<uint8_t> bytes){
  MidiStreamReader reader(4);
  Packets out;
  for(uint8_t b : bytes){
    MidiMessage m = reader.read(b);
    if(m.packed)
      out.push_back(m.packed);
  }
  return out;
}

static void channelMessages(){
  CHECK(parse({0x90, 60, 100}) == Packets({pkt(0x9, 0x90, 60, 100)}));
  CHECK(parse({0xc3, 5}) == Packets({pkt(0xc, 0xc3, 5)}));
  CHECK(parse({0xd0, 7}) == Packets({pkt(0xd, 0xd0, 7)}));
  CHECK(parse({0xe1, 0x00, 0x40}) == Packets({pkt(0xe, 0xe1, 0x00, 0x40)}));
}

// #95
static void runningStatus(){
  CHECK(parse({0x90, 60, 100, 62, 101, 64, 0}) ==
	Packets({pkt(0x9, 0x90, 60, 100), pkt(0x9, 0x90, 62, 101), pkt(0x9, 0x90, 64, 0)}));
  CHECK(parse({0xc0, 1, 2, 3}) == Packets({pkt(0xc, 0xc0, 1), pkt(0xc, 0xc0, 2), pkt(0xc, 0xc0, 3)}));
  // system common cancels running status
  CHECK(parse({0x90, 60, 100, 0xf3, 4, 62, 101}) ==
	Packets({pkt(0x9, 0x90, 60, 100), pkt(0x2, 0xf3, 4)}));
  // data bytes before any status byte are ignored
  CHECK(parse({1, 2, 0xb0, 7, 127}) == Packets({pkt(0xb, 0xb0, 7, 127)}));
}

static void realtime(){
  // a timing clock inside a note on, and inside a sysex
  CHECK(parse({0x90, 0xf8, 60, 100}) == Packets({pkt(0xf, 0xf8), pkt(0x9, 0x90, 60, 100)}));
  CHECK(parse({0xf0, 0x7d, 0xf8, 0x52, 0xf7}) ==
	Packets({pkt(0xf, 0xf8), pkt(0x4, 0xf0, 0x7d, 0x52), pkt(0x5, 0xf7)}));
  CHECK(parse({0xfa, 0xfc, 0xfe}) == Packets({pkt(0xf, 0xfa), pkt(0xf, 0xfc), pkt(0xf, 0xfe)}));
}

// #96: every byte of a sysex message, ending with the right EOX packet
static void sysex(){
  CHECK(parse({0xf0, 0xf7}) == Packets({pkt(0x6, 0xf0, 0xf7)}));
  CHECK(parse({0xf0, 1, 0xf7}) == Packets({pkt(0x7, 0xf0, 1, 0xf7)}));
  CHECK(parse({0xf0, 1, 2, 0xf7}) == Packets({pkt(0x4, 0xf0, 1, 2), pkt(0x5, 0xf7)}));
  CHECK(parse({0xf0, 1, 2, 3, 0xf7}) == Packets({pkt(0x4, 0xf0, 1, 2), pkt(0x6, 3, 0xf7)}));
  CHECK(parse({0xf0, 1, 2, 3, 4, 0xf7}) == Packets({pkt(0x4, 0xf0, 1, 2), pkt(0x7, 3, 4, 0xf7)}));
  std::vector<uint8_t> long_msg = {0xf0};
  for(int i = 0; i < 100; ++i)
    long_msg.push_back(i);
  long_msg.push_back(0xf7);
  Packets p = parse(long_msg);
  CHECK(p.size() == 34); // 102 bytes: 33 full packets and EOX3
  size_t n = 0;
  for(uint32_t x : p){
    MidiMessage m(x);
    int cin = m.data[0] & 0x0f;
    n += cin == 0x4 ? 3 : cin - 0x4;
  }
  CHECK(n == long_msg.size());
  // a status byte ends a sysex; the new message follows
  CHECK(parse({0xf0, 1, 0x90, 60, 100}) == Packets({pkt(0x7, 0xf0, 1, 0xf7), pkt(0x9, 0x90, 60, 100)}));
  // a stray EOX is ignored
  CHECK(parse({0xf7, 0x90, 60, 100}) == Packets({pkt(0x9, 0x90, 60, 100)}));
}

static void systemCommon(){
  CHECK(parse({0xf1, 0x23}) == Packets({pkt(0x2, 0xf1, 0x23)}));
  CHECK(parse({0xf2, 1, 2}) == Packets({pkt(0x3, 0xf2, 1, 2)}));
  CHECK(parse({0xf6}) == Packets({pkt(0xf, 0xf6)}));
  CHECK(parse({0xf4, 1, 0xf5, 2}) == Packets());
}

// #97
static void programChange(){
  MidiMessage m(pkt(0xc, 0xc2, 17));
  CHECK(m.getProgramChange() == 17);
}

int main(){
  channelMessages();
  runningStatus();
  realtime();
  sysex();
  systemCommon();
  programChange();
  printf("MidiStreamReaderTest: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}
