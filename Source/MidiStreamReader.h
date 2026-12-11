#ifndef _MidiStreamReader_h_
#define _MidiStreamReader_h_

#include <inttypes.h>
#include "MidiStatus.h"
#include "MidiMessage.h"

/**
 * Parses a serial MIDI byte stream into USB MIDI event packets, one byte at a
 * time. read() returns an empty message (packed == 0) until a packet is
 * complete. Handles running status, system realtime bytes anywhere in the
 * stream, and sysex split into 3-byte packets ending with EOX1, EOX2 or EOX3.
 */
class MidiStreamReader {
protected:
  uint8_t buffer[3];
  uint8_t pos;            // bytes in buffer
  uint8_t runningStatus;  // last channel status byte, or 0
  bool sysex;             // inside a sysex message
  uint8_t cn;             // Cable Number (CN) for USB MIDI, in the high nibble
public:
  MidiStreamReader(uint8_t cn) :
    pos(0), runningStatus(0), sysex(false), cn(cn<<4) {}

  void clear(){
    pos = 0;
    runningStatus = 0;
    sysex = false;
  }

  MidiMessage read(unsigned char data);

private:
  MidiMessage endSysex();
};

#endif /* _MidiStreamReader_h_ */
