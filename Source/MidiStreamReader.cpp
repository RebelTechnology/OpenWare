#include "MidiStreamReader.h"

/* number of data bytes after a status byte */
static uint8_t getDataLength(uint8_t status){
  switch(status & MIDI_STATUS_MASK){
  case PROGRAM_CHANGE:
  case CHANNEL_PRESSURE:
    return 1;
  case SYSTEM_COMMON:
    switch(status){
    case TIME_CODE_QUARTER_FRAME:
    case SONG_SELECT:
      return 1;
    case SONG_POSITION_PTR:
      return 2;
    default:
      return 0;
    }
  default:
    return 2;
  }
}

/* code index number of a complete message starting with status */
static uint8_t getCodeIndex(uint8_t status){
  if(status < SYSTEM_COMMON)
    return status >> 4; // channel messages: CIN is the status nibble
  return getDataLength(status) == 1 ? USB_COMMAND_2BYTE_SYSTEM_COMMON : USB_COMMAND_3BYTE_SYSTEM_COMMON;
}

MidiMessage MidiStreamReader::endSysex(){
  // pos is 0, 1 or 2 here: buffer holds the bytes before EOX
  buffer[pos++] = SYSEX_EOX;
  MidiMessage msg(cn|(USB_COMMAND_SYSEX_EOX1 + pos - 1), buffer[0],
		  pos > 1 ? buffer[1] : 0, pos > 2 ? buffer[2] : 0);
  pos = 0;
  sysex = false;
  return msg;
}

MidiMessage MidiStreamReader::read(unsigned char data){
  if(data >= TIMING_CLOCK){
    // system realtime: may appear anywhere, also inside other messages
    if(data == RESERVED_F9 || data == RESERVED_FD)
      return MidiMessage();
    return MidiMessage(cn|USB_COMMAND_SINGLE_BYTE, data, 0, 0);
  }
  if(data == SYSEX_EOX)
    return sysex ? endSysex() : MidiMessage();
  if(data >= STATUS_BYTE){
    // any other status byte ends a sysex message
    MidiMessage ret = sysex ? endSysex() : MidiMessage();
    pos = 0;
    if(data == SYSEX){
      sysex = true;
      buffer[pos++] = data;
      return ret;
    }
    if(data < SYSTEM_COMMON){
      runningStatus = data;
    }else{
      runningStatus = 0; // system common cancels running status
      if(data == RESERVED_F4 || data == RESERVED_F5)
	return ret;
      if(data == TUNE_REQUEST){
	// one packet per byte: a tune request that ends a sysex is lost
	return ret.packed ? ret : MidiMessage(cn|USB_COMMAND_SINGLE_BYTE, data, 0, 0);
      }
    }
    buffer[pos++] = data;
    return ret;
  }
  // data byte
  if(sysex){
    buffer[pos++] = data;
    if(pos == 3){
      pos = 0;
      return MidiMessage(cn|USB_COMMAND_SYSEX, buffer[0], buffer[1], buffer[2]);
    }
    return MidiMessage();
  }
  if(pos == 0){
    if(runningStatus == 0)
      return MidiMessage(); // no status yet: ignore
    buffer[pos++] = runningStatus;
  }
  buffer[pos++] = data;
  if(pos < 1 + getDataLength(buffer[0]))
    return MidiMessage();
  pos = 0;
  uint8_t d2 = getDataLength(buffer[0]) == 2 ? buffer[2] : 0;
  return MidiMessage(cn|getCodeIndex(buffer[0]), buffer[0], buffer[1], d2);
}
