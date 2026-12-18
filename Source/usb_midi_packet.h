#ifndef __USB_MIDI_PACKET_H
#define __USB_MIDI_PACKET_H

#include <stdint.h>
#include <stdbool.h>
#include "MidiStatus.h"

/*
 * Check a 4-byte USB-MIDI event packet (USB MIDI 1.0, table 4-1): the Code
 * Index Number (low nibble of byte 0) must agree with the MIDI bytes that
 * follow, and data bytes must be below 0x80. The cable number is not checked.
 *
 * This rejects packets that are not MIDI, such as the one uninitialised
 * 64-byte bulk IN packet an Alesis Q49 sends after power-up.
 */
static inline bool usb_midi_packet_valid(const uint8_t* p){
  const uint8_t cin = p[0] & 0x0f;
  const uint8_t status = p[1];
  switch(cin){
  case USB_COMMAND_2BYTE_SYSTEM_COMMON: // MTC quarter frame, song select
    return (status == TIME_CODE_QUARTER_FRAME || status == SONG_SELECT) && p[2] < 0x80;
  case USB_COMMAND_3BYTE_SYSTEM_COMMON: // song position pointer
    return status == SONG_POSITION_PTR && p[2] < 0x80 && p[3] < 0x80;
  case USB_COMMAND_SYSEX: // sysex starts or continues
    return (status == SYSEX || status < 0x80) && p[2] < 0x80 && p[3] < 0x80;
  case USB_COMMAND_SYSEX_EOX1: // sysex ends with one byte, or tune request
    return status == SYSEX_EOX || status == TUNE_REQUEST;
  case USB_COMMAND_SYSEX_EOX2:
    return (status == SYSEX || status < 0x80) && p[2] == SYSEX_EOX;
  case USB_COMMAND_SYSEX_EOX3:
    return (status == SYSEX || status < 0x80) && p[2] < 0x80 && p[3] == SYSEX_EOX;
  case USB_COMMAND_NOTE_OFF:
  case USB_COMMAND_NOTE_ON:
  case USB_COMMAND_POLY_KEY_PRESSURE:
  case USB_COMMAND_CONTROL_CHANGE:
  case USB_COMMAND_PITCH_BEND_CHANGE:
    return (status >> 4) == cin && p[2] < 0x80 && p[3] < 0x80;
  case USB_COMMAND_PROGRAM_CHANGE:
  case USB_COMMAND_CHANNEL_PRESSURE:
    return (status >> 4) == cin && p[2] < 0x80;
  case USB_COMMAND_SINGLE_BYTE:
    // one unparsed byte; the unused bytes are reserved and must be 0
    return p[2] == 0 && p[3] == 0;
  default: // 0x0 and 0x1 are reserved
    return false;
  }
}

#endif /* __USB_MIDI_PACKET_H */
