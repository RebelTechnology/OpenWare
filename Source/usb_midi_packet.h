#ifndef __USB_MIDI_PACKET_H
#define __USB_MIDI_PACKET_H

#include <stdint.h>
#include <stdbool.h>

/*
 * Check a 4-byte USB-MIDI event packet (USB MIDI 1.0, table 4-1): the bytes
 * after the header must look like what the Code Index Number (low nibble of
 * byte 0) says they are. The cable number is not checked.
 *
 * The check is deliberately permissive: it never rejects a valid packet,
 * because dropping real MIDI is worse than passing on some junk. It looks
 * only at whether each byte is a data byte (below 0x80), a channel status
 * (0x80 to 0xef) or a system byte (0xf0 and up):
 * - channel messages (CIN 8 to E): channel status, then data bytes
 * - system common and single-byte sysex end (CIN 2, 3, 5): system byte, then data bytes
 * - sysex (CIN 4, 6, 7): system byte or data, then data bytes, except that
 *   the last byte of a sysex end (CIN 6, 7) must be 0x80 or above (EOX)
 * - single byte (CIN F): any byte
 * - CIN 0 and 1 are reserved: never valid
 * Padding bytes (the unused bytes of 1- and 2-byte messages) are not checked.
 *
 * It does not check that a channel status agrees with the CIN, or which system
 * byte it is. It rejects packets that are not MIDI, such as the uninitialised
 * 64-byte bulk IN packet an Alesis Q49 sends after power-up.
 *
 * Bit h of allowed[cin] is set if pattern h is allowed, where
 * h = (p[1] >= 0x80) | (p[2] >= 0x80) << 1 | (p[3] >= 0x80) << 2 | (p[1] >= 0xf0) << 3.
 */
static inline bool usb_midi_packet_valid(const uint8_t* p){
  static const uint16_t allowed[16] = {
    0x0000, 0x0000, 0x2200, 0x0200, 0x0201, 0xaa00, 0x8844, 0x2010,
    0x0002, 0x0002, 0x0002, 0x0002, 0x0022, 0x0022, 0x0002, 0xaaff
  };
  const uint8_t h = (p[1] >> 7) | ((p[2] >> 7) << 1) | ((p[3] >> 7) << 2) | ((p[1] >= 0xf0) << 3);
  return (allowed[p[0] & 0x0f] >> h) & 1;
}

#endif /* __USB_MIDI_PACKET_H */
