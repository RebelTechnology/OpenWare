#include <string.h>
#include "MidiHandler.h"
#include "MidiStatus.h"
#include "MidiController.h"
#include "OpenWareMidiControl.h"
#include "FirmwareLoader.hpp"
#include "ApplicationSettings.h"
#include "errorhandlers.h"
#include "VersionToken.h"
#include "ProgramHeader.h"
#include "PatchRegistry.h"
#ifdef USE_CODEC
#include "Codec.h"
#endif
#include "Owl.h"
#include "Storage.h"
#ifndef USE_BOOTLOADER_MODE
#include "BootloaderStorage.h"
#include "cmsis_os.h"
#endif
#ifdef USE_DIGITALBUS
#include "bus.h"
#endif

#ifndef min
#define min(a,b) ((a)<(b)?(a):(b))
#endif
#ifndef max
#define max(a,b) ((a)>(b)?(a):(b))
#endif

FirmwareLoader loader;

MidiHandler::MidiHandler() : channel(MIDI_OMNI_CHANNEL) {
  // memset(midi_values, 0, NOF_PARAMETERS*sizeof(uint16_t));
}

void MidiHandler::handlePitchBend(uint8_t status, uint16_t value){}

void MidiHandler::handleNoteOn(uint8_t status, uint8_t note, uint8_t velocity){}

void MidiHandler::handleNoteOff(uint8_t status, uint8_t note, uint8_t velocity){}

void MidiHandler::handleProgramChange(uint8_t status, uint8_t pid){
  if(channel != MIDI_OMNI_CHANNEL && channel != getChannel(status))
    return;
  if(program.isFlashWritePending()){
    // the flash task still reads the stored upload from patch memory,
    // which the new patch would take for its heap
    error(PROGRAM_ERROR, "Busy storing upload");
    return;
  }
  if(pid == 0){
    runProgram();
  }else{
    // the upload buffer is also patch memory: starting a patch would
    // zero-fill it as heap, so drop the upload first
    if(loader.isLoading())
      loader.setError("Upload cancelled by program change");
    program.loadProgram(pid);
    program.resetProgram(true);
  }
}

void MidiHandler::handleControlChange(uint8_t status, uint8_t cc, uint8_t value){
  if(channel != MIDI_OMNI_CHANNEL && channel != getChannel(status))
    return;
  switch(cc){
#ifdef USE_CODEC
  case MIDI_CC_VOLUME:
    codec.setOutputGain(value);
    break;
#endif
  case PATCH_PARAMETER_A:
    setParameterValue(PARAMETER_A, value<<5); // scale from 7bit to 12bit value
    break;
  case PATCH_PARAMETER_B:
    setParameterValue(PARAMETER_B, value<<5);
    break;
  case PATCH_PARAMETER_C:
    setParameterValue(PARAMETER_C, value<<5);
    break;
  case PATCH_PARAMETER_D:
    setParameterValue(PARAMETER_D, value<<5);
    break;
  case PATCH_PARAMETER_E:
    setParameterValue(PARAMETER_E, value<<5);
    break;
  case MIDI_CC_MODULATION:
    setParameterValue(PARAMETER_F, value<<5);
    break;
  case MIDI_CC_EFFECT_CTRL_1:
    setParameterValue(PARAMETER_G, value<<5);
    break;
  case MIDI_CC_EFFECT_CTRL_2:
    setParameterValue(PARAMETER_H, value<<5);
    break;
#if defined USE_ADC && !defined OWL_WAVETABLE /* as in Owl.cpp, which starts the ADC */
  case PATCH_CONTROL: {
    /* Remote control: 0=local (ADC on), 127=MIDI (ADC off) */
    extern ADC_HandleTypeDef ADC_PERIPH;
    bool running = HAL_ADC_GetState(&ADC_PERIPH) & HAL_ADC_STATE_REG_BUSY;
    bool remote = value >= 64;
    if(remote && running){
      if(HAL_ADC_Stop_DMA(&ADC_PERIPH) != HAL_OK)
	error(CONFIG_ERROR, "ADC Stop failed");
    }else if(!remote && !running){
      extern uint16_t adc_values[NOF_ADC_VALUES];
      if(HAL_ADC_Start_DMA(&ADC_PERIPH, (uint32_t*)adc_values, NOF_ADC_VALUES) != HAL_OK)
	error(CONFIG_ERROR, "ADC Start failed");
      __HAL_DMA_DISABLE_IT(ADC_PERIPH.DMA_Handle, DMA_IT_HT);
    }
    break;
  }
#endif
  case PATCH_BUTTON:
    setButtonValue(PUSHBUTTON, value < 64 ? 0 : 255);
    break;
  case PATCH_BUTTON_ON:
    setButtonValue(value, 255);
    break;
  case PATCH_BUTTON_OFF:
    setButtonValue(value, 0);
    break;
  case REQUEST_SETTINGS:
    switch(value){
    case 0:
    case 127:
      midi_tx.sendDeviceInfo();
      break;
    case SYSEX_PRESET_NAME_COMMAND:
      midi_tx.sendPatchNames();
      break;
    case SYSEX_CONFIGURATION_COMMAND:
      midi_tx.sendSettings();
      break;
    case SYSEX_RESOURCE_NAME_COMMAND:
      midi_tx.sendResourceNames();
      break;
    case SYSEX_FIRMWARE_VERSION:
      midi_tx.sendFirmwareVersion();
      break;
    case SYSEX_DEVICE_ID:
      midi_tx.sendDeviceId();
      break;
    case SYSEX_DEVICE_STATS:
      midi_tx.sendDeviceStats();
      break;
    case SYSEX_BOOTLOADER_VERSION:
      midi_tx.sendBootloaderVersion();
      break;
    case SYSEX_PROGRAM_MESSAGE:
      midi_tx.sendProgramMessage();
      break;
    case SYSEX_PROGRAM_STATS:
      midi_tx.sendStatus();
      break;
    case PATCH_BUTTON:
      midi_tx.sendCc(PUSHBUTTON, getButtonValue(PUSHBUTTON) ? 127 : 0);
      break;
    }
    break;
  default:
    if(cc >= PATCH_PARAMETER_AA && cc <= PATCH_PARAMETER_DH)
      setParameterValue(PARAMETER_AA+(cc-PATCH_PARAMETER_AA), value<<5);
    break;
  }
}

void MidiHandler::handleSystemRealTime(uint8_t cmd){
}

void MidiHandler::handleSystemCommon(uint8_t cmd1, uint8_t cmd2){
}

void MidiHandler::handleSystemCommon(uint8_t cmd1, uint8_t cmd2, uint8_t cmd3){
}

void MidiHandler::handleChannelPressure(uint8_t status, uint8_t value){
}

void MidiHandler::handlePolyKeyPressure(uint8_t status, uint8_t note, uint8_t value){
}

void MidiHandler::updateCodecSettings(){
#ifdef USE_CODEC
  codec.reset();
#endif
  program.resetProgram(true);
}

#define HEXCODE(x) ((uint16_t)(((x)[1]<<8)|(x)[0]))

void MidiHandler::handleProgramMessage(uint8_t* data, uint16_t size){
  // we've received a message destined for the patch
  data[size] = '\0'; // terminate string, overwriting 0xf7
  owl.handleMessage((const char*)data, size);
}

void MidiHandler::handleConfigurationCommand(uint8_t* data, uint16_t size){
  if(size < 3) // size may be 3 or more depending on number of digits in value
    return;
  uint16_t hex = HEXCODE(data);
  int32_t value = strtol((char*)data+2, NULL, 16);
  switch(hex){
  case HEXCODE(SYSEX_CONFIGURATION_AUDIO_RATE):
    settings.audio_samplingrate = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_AUDIO_BLOCKSIZE):
    settings.audio_blocksize = value;
    updateCodecSettings();
    break;
  case HEXCODE(SYSEX_CONFIGURATION_AUDIO_BITDEPTH):
    settings.audio_bitdepth = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_AUDIO_DATAFORMAT):
    settings.audio_dataformat = value;
    break;
#ifdef USE_CODEC
  case HEXCODE(SYSEX_CONFIGURATION_CODEC_SWAP):
    settings.audio_codec_swaplr = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_CODEC_BYPASS):
    settings.audio_codec_bypass = value;
    codec.bypass(value);
    break;
  case HEXCODE(SYSEX_CONFIGURATION_CODEC_INPUT_GAIN):
    settings.audio_input_gain = value;  
    codec.setInputGain(settings.audio_input_gain);
    break;
  case HEXCODE(SYSEX_CONFIGURATION_CODEC_OUTPUT_GAIN):
    settings.audio_output_gain = value;  
    codec.setOutputGain(settings.audio_output_gain);
    break;
  case HEXCODE(SYSEX_CONFIGURATION_CODEC_HIGHPASS):
    codec.setHighPass(value);
    break;
#endif
  case HEXCODE(SYSEX_CONFIGURATION_PC_BUTTON):
    settings.program_change_button = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_INPUT_OFFSET):
    settings.input_offset = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_INPUT_SCALAR):
    settings.input_scalar = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_OUTPUT_OFFSET):
    settings.output_offset = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_OUTPUT_SCALAR):
    settings.output_scalar = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_MIDI_INPUT_CHANNEL):
    midiSetInputChannel(max(-1, min(15, value)));
    break;
  case HEXCODE(SYSEX_CONFIGURATION_MIDI_OUTPUT_CHANNEL):
    midiSetOutputChannel(max(-1, min(15, value)));
    break;
#ifndef USE_BOOTLOADER_MODE
  case HEXCODE(SYSEX_CONFIGURATION_BOOTLOADER_LOCK):
    if (value)
      bootloader.lock();
    else
      bootloader.unlock();
    break;
#endif
#ifdef USE_DIGITALBUS
  case HEXCODE(SYSEX_CONFIGURATION_BUS_ENABLE):
    settings.bus_enabled = value;
    break;
  case HEXCODE(SYSEX_CONFIGURATION_BUS_FORWARD_MIDI):
    settings.bus_forward_midi = value;
    break;
#endif
#ifdef OWL_PEDAL
  case HEXCODE(SYSEX_CONFIGURATION_EXPRESSION_PEDAL):
    settings.expression_mode = value;
    break;    
#endif
  }
}

void MidiHandler::handleSettingsResetCommand(uint8_t* data, uint16_t size){
  settings.reset();
  updateCodecSettings();
}

void MidiHandler::handleSettingsStoreCommand(uint8_t* data, uint16_t size){
  settings.saveToFlash(true);
}

void MidiHandler::handleFirmwareUploadCommand(uint8_t* data, uint16_t size){
  int32_t ret = loader.handleFirmwareUpload(data, size);
  if(ret == 0 && loader.getDataSize() > 0){
    owl.setOperationMode(LOAD_MODE);
    setProgress((uint64_t)loader.getLoadedSize()*4095/loader.getDataSize(), "Loading");
  }
}

void MidiHandler::handleFirmwareRunCommand(uint8_t* data, uint16_t size){
  runProgram();
}

void MidiHandler::runProgram(){
  if(loader.isReady() && loader.setPatchSlot(0)){
    program.exitProgram(true);
    program.loadDynamicProgram(loader.getResourceHeader());
    loader.clear();
    program.startProgram(true);    
  }else{
    error(PROGRAM_ERROR, "No program to run");
  }
}

void MidiHandler::handleFlashEraseCommand(uint8_t* data, uint16_t size){
  if(size == 5){
    uint32_t slot = loader.decodeInt(data);
    program.eraseFromFlash(slot);
  }else if(size == 0){
    program.eraseFromFlash(0xff);
  }else{
    error(PROGRAM_ERROR, "Invalid FLASH ERASE command");
  }
}

void MidiHandler::handleFirmwareFlashCommand(uint8_t* data, uint16_t size){
  if(loader.isReady() && size == 5){
    uint32_t checksum = loader.decodeInt(data);
    if(checksum == loader.getChecksum()){
      // Bootloader size would be exactly 32k/64k due to token added in its end. So
      // alignment is not expected to become an issue here (unless >16 bytes would be necessary).
      extern char _ISR_VECTOR_SIZE;
      VersionToken* token = reinterpret_cast<VersionToken*>(
        loader.getData() + (uint32_t)&_ISR_VECTOR_SIZE);
      if (token->magic != BOOTLOADER_MAGIC) {
        error(PROGRAM_ERROR, "Invalid bootloader");
      }
      else if (token->hardware_id != HARDWARE_ID) {
        error(PROGRAM_ERROR, "Invalid hardware ID");
      }
      else {
        // The flash task restarts the program when it is done. Starting it
        // now would let the patch reuse the memory the image is copied from.
        program.saveToFlash(0xfe, loader.getData(), loader.getDataSize());
      }
    }else{
      error(PROGRAM_ERROR, "Invalid FLASH checksum");
    }
  }else{
    error(PROGRAM_ERROR, "Invalid FLASH command");
  }
  loader.clear();
}

void MidiHandler::handleFirmwareSendCommand(uint8_t* data, uint16_t size){
  uint32_t slot = loader.decodeInt(data);
  Resource* resource = NULL;
  if(slot-1 < MAX_NUMBER_OF_PATCHES-1)
    resource = registry.getPatch(slot-1);
  else if(slot-MAX_NUMBER_OF_PATCHES < MAX_NUMBER_OF_RESOURCES)
    resource = registry.getResource(slot-MAX_NUMBER_OF_PATCHES);
  if(resource != NULL)
    midi_tx.sendResource(resource);
    // program.sendResource(resource);
  else
    error(PROGRAM_ERROR, "Invalid SEND command");
}

void MidiHandler::handleFirmwareStoreCommand(uint8_t* data, uint16_t size){
  if(loader.isReady() && size == 5){
    uint32_t slot = loader.decodeInt(data);
    if(slot < 1 || slot >= MAX_NUMBER_OF_PATCHES)
      error(PROGRAM_ERROR, "Invalid STORE slot");
    else if(loader.setPatchSlot(slot))
      program.saveToFlash(slot, loader.getResourceHeader(), loader.getDataSize());
  }else{
    error(PROGRAM_ERROR, "Invalid STORE command");
  }
  loader.clear();
}

void MidiHandler::handleFirmwareSaveCommand(uint8_t* data, uint16_t size){
  if(loader.isReady() && size > 1){
    const char* name = (const char*)data;
    if(loader.setResourceName(name, size))
      program.saveToFlash(0, loader.getResourceHeader(), loader.getDataSize());      
  }else{
    error(PROGRAM_ERROR, "Invalid SAVE command");
  }
  loader.clear();
}

void MidiHandler::handleSysEx(uint8_t* data, uint16_t size){
  if(size < 5 || data[1] != MIDI_SYSEX_MANUFACTURER)     
    return;
  if(data[2] != MIDI_SYSEX_OMNI_DEVICE && data[2] != (MIDI_SYSEX_OWL_DEVICE | channel))
    // not for us
    return;
  switch(data[3]){
  case SYSEX_CONFIGURATION_COMMAND:
    handleConfigurationCommand(data+4, size-5);
    break;
  case SYSEX_DEVICE_RESET_COMMAND:
    device_reset();
    break;
  case SYSEX_BOOTLOADER_COMMAND:
#ifdef USE_DFU_BOOTLOADER
    device_dfu();
#else
    device_bootloader();
#endif
    break;
  case SYSEX_PROGRAM_MESSAGE:
    handleProgramMessage(data+4, size-5);
    break;
  case SYSEX_FIRMWARE_UPLOAD:
    handleFirmwareUploadCommand(data+1, size-2);
    break;
  case SYSEX_FIRMWARE_RUN:
    handleFirmwareRunCommand(data+4, size-5);
    break;
  case SYSEX_FIRMWARE_STORE:
    handleFirmwareStoreCommand(data+4, size-5);
    break;
  case SYSEX_FIRMWARE_SEND:
    handleFirmwareSendCommand(data+4, size-5);
    break;
  case SYSEX_FIRMWARE_FLASH:
    handleFirmwareFlashCommand(data+4, size-5);
    break;
  case SYSEX_FIRMWARE_SAVE:
    handleFirmwareSaveCommand(data+4, size-5);
    break;
  case SYSEX_FLASH_ERASE:
    handleFlashEraseCommand(data+4, size-5);
    break;
  case SYSEX_SETTINGS_RESET:
    handleSettingsResetCommand(data+4, size-5);
    break;
  case SYSEX_SETTINGS_STORE:
    handleSettingsStoreCommand(data+4, size-5);
    break;
  default:
    error(PROGRAM_ERROR, "Invalid SysEx Message");
    break;
  }
}

int8_t MidiHandler::getChannel(uint8_t status){
  return status & MIDI_CHANNEL_MASK;
}
