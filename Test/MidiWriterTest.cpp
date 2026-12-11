/* Host unit test for the MIDI output buffers in Source/MidiWriter.cpp, with
 * USB and UART transfers that read the buffer when they complete, as the
 * hardware does: make -C Test */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <random>
#include "MidiWriter.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

// a transfer in flight: the peripheral reads the buffer later
struct Link {
  bool connected = true;
  const uint8_t* data = NULL;
  size_t len = 0;
  std::vector<uint8_t> received;
  bool ready(){ return data == NULL; }
  void start(const uint8_t* d, size_t l){ data = d; len = l; }
  void complete(){
    if(data)
      received.insert(received.end(), data, data+len);
    data = NULL;
  }
};
static Link usb, uart;

extern "C" {
  uint8_t usbd_midi_connected(void){ return usb.connected; }
  uint8_t usbd_midi_ready(void){ return usb.ready(); }
  void usbd_midi_tx(uint8_t* buf, uint32_t len){ if(usb.connected) usb.start(buf, len); }
  bool uart_ready(){ return uart.ready(); }
  void uart_tx(uint8_t* buf, size_t len){ uart.start(buf, len); }
}

// the USB-MIDI packets sendSysEx() makes of a message
static std::vector<uint8_t> usbPackets(const std::vector<uint8_t>& msg){
  std::vector<uint8_t> out = {0x04, 0xf0, 0x7d, 0x20};
  size_t i = 0;
  for(; i + 3 <= msg.size(); i += 3)
    out.insert(out.end(), {0x04, msg[i], msg[i+1], msg[i+2]});
  switch(msg.size() - i){
  case 0: out.insert(out.end(), {0x05, 0xf7, 0, 0}); break;
  case 1: out.insert(out.end(), {0x06, msg[i], 0xf7, 0}); break;
  case 2: out.insert(out.end(), {0x07, msg[i], msg[i+1], 0xf7}); break;
  }
  return out;
}

// true if got is a run of whole packets of want, in order, some maybe missing
static bool isPacketSubsequence(const std::vector<uint8_t>& got, const std::vector<uint8_t>& want, size_t packet){
  size_t j = 0;
  for(size_t i = 0; i < got.size(); i += packet){
    while(j < want.size() && memcmp(&got[i], &want[j], packet) != 0)
      j += packet;
    if(j >= want.size())
      return false;
    j += packet;
  }
  return got.size() % packet == 0;
}

static std::vector<uint8_t> makeMessage(size_t len, std::mt19937& rng){
  std::vector<uint8_t> m(len);
  for(auto& b : m) b = rng() & 0x7f;
  return m;
}

static void drain(MidiWriter& tx){
  for(int k = 0; k < 10000 && !(usb.ready() && uart.ready()); ++k){
    usb.complete();
    uart.complete();
    tx.transmit();
  }
  for(int k = 0; k < 10; ++k){
    tx.transmit();
    usb.complete();
    uart.complete();
  }
}

// a sender that waits for room, as SendResourceTask does, loses nothing on USB
static void flowControl(){
  MidiWriter tx;
  std::mt19937 rng(1);
  std::vector<uint8_t> want;
  for(int n = 0; n < 300; ++n){
    auto msg = makeMessage(238, rng);
    while(tx.getSysExCapacity() < msg.size()){
      tx.transmit();
      if(rng() % 3 == 0) usb.complete(); // the host reads at its own pace
      if(rng() % 50 == 0) uart.complete();
    }
    tx.sendSysEx(msg.data(), msg.size());
    auto p = usbPackets(msg);
    want.insert(want.end(), p.begin(), p.end());
    tx.transmit();
    if(rng() % 2) usb.complete();
  }
  drain(tx);
  CHECK(usb.received == want);
}

// a burst bigger than the buffer drops whole packets, and never sends data
// that was overwritten while in flight
static void burst(){
  usb = Link(); uart = Link();
  MidiWriter tx;
  std::mt19937 rng(2);
  std::vector<uint8_t> want, wantUart;
  for(int n = 0; n < 40; ++n){
    auto msg = makeMessage(100 + rng() % 150, rng);
    tx.sendSysEx(msg.data(), msg.size());
    auto p = usbPackets(msg);
    want.insert(want.end(), p.begin(), p.end());
    for(size_t i = 0; i < p.size(); i += 4)
      wantUart.insert(wantUart.end(), &p[i+1], &p[i+4]);
    tx.transmit(); // starts a transfer that completes much later
    if(n % 10 == 9) usb.complete();
  }
  drain(tx);
  CHECK(!usb.received.empty());
  CHECK(isPacketSubsequence(usb.received, want, 4));
  CHECK(isPacketSubsequence(uart.received, wantUart, 3));
}

// with USB disconnected nothing drains, so a sender must not wait for it
static void disconnected(){
  usb = Link(); uart = Link();
  usb.connected = false;
  MidiWriter tx;
  CHECK(tx.getSysExCapacity() > 1000);
}

int main(){
  flowControl();
  burst();
  disconnected();
  printf("MidiWriterTest: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}
