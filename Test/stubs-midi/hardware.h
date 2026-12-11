/* Host test stand-in for a board with USB device MIDI and UART MIDI out,
 * as used by MidiWriterTest. */
#ifndef __HARDWARE_H
#define __HARDWARE_H
#define USE_USBD_FS
#define USE_UART_MIDI_TX
#define USE_BOOTLOADER_MODE /* no FreeRTOS on the host */
#define DMA_RAM
#endif
