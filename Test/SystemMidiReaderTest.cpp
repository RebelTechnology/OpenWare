/* Host unit test for SystemMidiReader in Source/MidiReader.cpp: make -C Test.
 * MidiHandler's handlers are defined here and record what the reader passes on. */
#include <cstdint>
#include <cstdio>
#include <vector>
#include "MidiReader.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

static std::vector<std::vector<uint8_t>> sysex;
static std::vector<uint8_t> realtime;
static int errors = 0;

MidiHandler::MidiHandler() : channel(0) {}
void MidiHandler::handleSysEx(uint8_t* data, uint16_t size){ sysex.push_back(std::vector<uint8_t>(data, data+size)); }
void MidiHandler::handleSystemRealTime(uint8_t cmd){ realtime.push_back(cmd); }
void MidiHandler::handleProgramChange(uint8_t, uint8_t){}
void MidiHandler::handleControlChange(uint8_t, uint8_t, uint8_t){}
void MidiHandler::handleNoteOff(uint8_t, uint8_t, uint8_t){}
void MidiHandler::handleNoteOn(uint8_t, uint8_t, uint8_t){}
void MidiHandler::handlePitchBend(uint8_t, uint16_t){}
void MidiHandler::handleSystemCommon(uint8_t, uint8_t){}
void MidiHandler::handleSystemCommon(uint8_t, uint8_t, uint8_t){}
void MidiHandler::handleChannelPressure(uint8_t, uint8_t){}
void MidiHandler::handlePolyKeyPressure(uint8_t, uint8_t, uint8_t){}
extern "C" void error(int8_t, const char*){ errors++; }

static SystemMidiReader reader;

static void frame(uint8_t cin, uint8_t a, uint8_t b = 0, uint8_t c = 0){
  uint8_t f[4] = {cin, a, b, c};
  reader.readMidiFrame(f);
}

// a sysex message of n data bytes as USB MIDI packets
static std::vector<uint8_t> sendSysEx(size_t n){
  std::vector<uint8_t> msg = {0xf0};
  for(size_t i = 0; i < n; ++i)
    msg.push_back(i & 0x7f);
  msg.push_back(0xf7);
  size_t i = 0;
  for(; msg.size() - i > 3; i += 3)
    frame(0x4, msg[i], msg[i+1], msg[i+2]);
  size_t rest = msg.size() - i;
  frame(0x4 + rest, msg[i], rest > 1 ? msg[i+1] : 0, rest > 2 ? msg[i+2] : 0);
  return msg;
}

static void complete(){
  sysex.clear();
  std::vector<uint8_t> msg = sendSysEx(20);
  CHECK(sysex.size() == 1 && sysex[0] == msg);
}

// after an oversized message the next one is received
static void overflowRecovers(){
  sysex.clear();
  errors = 0;
  sendSysEx(MIDI_SYSEX_BUFFER_SIZE + 10);
  CHECK(sysex.empty());
  CHECK(errors > 0);
  std::vector<uint8_t> msg = sendSysEx(20);
  CHECK(sysex.size() == 1 && sysex[0] == msg);
}

// #94: single byte packets inside a sysex, up to and past the buffer size
static void singleBytes(){
  sysex.clear();
  errors = 0;
  frame(0x4, 0xf0, 0x7d, 0x52);
  for(int i = 0; i < MIDI_SYSEX_BUFFER_SIZE + 10; ++i)
    frame(0xf, 0x01);
  frame(0xf, 0xf7);
  CHECK(sysex.empty());
  CHECK(errors > 0);
  frame(0x4, 0xf0, 0x7d, 0x52);
  frame(0xf, 0x01);
  frame(0xf, 0xf7);
  CHECK(sysex.size() == 1 && sysex[0] == std::vector<uint8_t>({0xf0, 0x7d, 0x52, 0x01, 0xf7}));
}

// an unfinished sysex is dropped when a new one starts
static void restart(){
  sysex.clear();
  frame(0x4, 0xf0, 1, 2);
  frame(0x4, 3, 4, 5);
  std::vector<uint8_t> msg = sendSysEx(10);
  CHECK(sysex.size() == 1 && sysex[0] == msg);
}

int main(){
  complete();
  overflowRecovers();
  singleBytes();
  restart();
  printf("SystemMidiReaderTest: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}
