#ifndef __FirmwareLoader_H__
#define __FirmwareLoader_H__

#include <math.h>
#include "crc32.h"
#include "sysex.h"
#include "device.h"
#include <stdint.h>
#include "errorhandlers.h"
#include "ProgramManager.h"
#include "ResourceHeader.h"

class FirmwareLoader {
public:
  size_t packageIndex = 0;
  uint8_t* buffer = NULL;
  size_t size;
  size_t index;
  uint32_t crc;
  bool ready;
public:
  void clear(){
    buffer = NULL;
    index = 0;
    packageIndex = 0;
    ready = false;
    crc = 0;
  }

  uint32_t getChecksum(){
    return crc;
  }

  bool isReady(){
    return ready;
  }

  /* true while the load buffer holds an upload, complete or not */
  bool isLoading(){
    return buffer != NULL;
  }

  int setError(const char* msg){
    error(PROGRAM_ERROR, msg);
    clear();
    return -1;
  }

  size_t getDataSize(){
    return size;
  }

  size_t getLoadedSize(){
    return index - sizeof(ResourceHeader);
  }

  size_t getTotalSize(){
    return size + sizeof(ResourceHeader);
  }

  uint8_t* getData(){
    return buffer + sizeof(ResourceHeader);
  }

  ResourceHeader* getResourceHeader(){
    return (ResourceHeader*)buffer;
  }

  /* Largest upload the load buffer takes, not counting the resource header.
   * The size symbols are weak: a link script without one leaves the upload
   * bounded by MAX_SYSEX_PAYLOAD_SIZE only. */
  size_t getCapacity(){
#if defined OWL_XIBECA || defined USE_EXTERNAL_RAM
    extern uint8_t _EXTRAM_SIZE __attribute__((weak));
    size_t capacity = (size_t)&_EXTRAM_SIZE;
#else
    extern uint8_t _PATCHRAM_SIZE __attribute__((weak));
    size_t capacity = (size_t)&_PATCHRAM_SIZE;
#endif
    if(capacity <= sizeof(ResourceHeader) ||
       capacity - sizeof(ResourceHeader) > MAX_SYSEX_PAYLOAD_SIZE)
      return MAX_SYSEX_PAYLOAD_SIZE;
    return capacity - sizeof(ResourceHeader);
  }

  void allocateBuffer(size_t size){
    size += sizeof(ResourceHeader);
#if defined OWL_XIBECA
    extern uint8_t _HEAP_D2, _HEAP_D2_SIZE;
    if(size <= (size_t)&_HEAP_D2_SIZE){
      // load into spare space without stopping patch first
      buffer = &_HEAP_D2;
    }else{
      // stop patch and use patch memory
      program.exitProgram(true);
      extern uint8_t _EXTRAM; // defined in link script
      buffer = &_EXTRAM;
    }
#elif defined USE_EXTERNAL_RAM
    // stop running program and free its memory
    program.exitProgram(true);
    extern uint8_t _EXTRAM; // defined in link script
    buffer = &_EXTRAM;
#else // required by devices with no ext mem
    // stop running program and free its memory
    program.exitProgram(true);
    extern uint8_t _PATCHRAM;
    buffer = &_PATCHRAM; 
#endif
    memset(buffer, 0, sizeof(ResourceHeader));
    index = sizeof(ResourceHeader); // start writing data after resource header
  }
  
  /* decode a 32-bit unsigned integer from 5 bytes of sysex encoded data */
  uint32_t decodeInt(uint8_t *data){
    uint8_t buf[4];
    sysex_to_data(data, buf, 5);
    uint32_t result = buf[3] | (buf[2] << 8L) | (buf[1] << 16L) | (buf[0] << 24L);
    return result;
  }

  int32_t beginFirmwareUpload(uint8_t* data, size_t length, size_t offset){
    clear();
    setErrorStatus(NO_ERROR);
    // first package
    if(length < 3+5+5)
      return setError("Invalid SysEx package");
    // the flash task may still be storing the previous upload from the buffer
    if(program.isFlashWritePending())
      return setError("Busy storing previous upload");
#ifndef USE_BOOTLOADER_MODE
    owl.setOperationMode(LOAD_MODE);
#endif
    // get firmware data size (decoded)
    size = decodeInt(data+offset);
    offset += 5; // it takes five 7-bit values to encode four bytes
    // allocate memory
    if(size > getCapacity())
      return setError("SysEx too big");
    allocateBuffer(size);
    packageIndex = 1;
    return 0;
  }

  int32_t receiveFirmwarePackage(uint8_t* data, size_t length, size_t offset){
    size_t encoded = length - offset; // caller checks length > offset
    size_t decoded = encoded - (encoded + 7) / 8; // one header byte per 7 data bytes
    if(decoded > getDataSize() - getLoadedSize())
      return setError("SysEx package too big");
    size_t len = sysex_to_data(data+offset, buffer+index, encoded);
    crc = crc32(buffer+index, len, crc);
    index += len;
    packageIndex++;
    return 0;
  }

  int32_t finishFirmwareUpload(uint8_t* data, size_t length, size_t offset){
    // last package: index and checksum
    if(length < offset + 5)
      return setError("Missing checksum");
    uint32_t checksum = decodeInt(data+offset);
    if(crc != checksum)
      return setError("Invalid SysEx checksum");
    ready = true;
    return index;
  }

  /* name: up to maxlen bytes, NUL terminated or ending with the message */
  bool setResourceName(const char* data, size_t maxlen){
    ResourceHeader* header = getResourceHeader();
    char name[sizeof(ResourceHeader::name)];
    size_t len = strnlen(data, maxlen < sizeof(name) ? maxlen : sizeof(name));
    if(len > 0 && len < sizeof(name)){
      memcpy(name, data, len);
      name[len] = '\0';
      size_t datasize = getDataSize();
      if(datasize <= MAX_SYSEX_PAYLOAD_SIZE){
	storage.writeResourceHeader(header, name, datasize, crc, RESOURCE_IN_MEMORY); // FLASH_DEFAULT_FLAGS);
	return true;
      }else{
	setError("Resource too big");
      }
    }else{
      setError("Invalid SAVE name");
    }
    return false;
  }

  bool setPatchSlot(uint8_t slot){
    ResourceHeader* header = getResourceHeader();
    ProgramHeader* program = (ProgramHeader*)getData();
    const char* name = program->programName;
    size_t datasize = getDataSize();
    // Slot MAX_NUMBER_OF_PATCHES is not a patch slot: SEND, FLASH_ERASE and
    // the resource names number the resources from it.
    if(slot >= MAX_NUMBER_OF_PATCHES){
      setError("Invalid STORE slot");
    }else if(datasize < sizeof(ProgramHeader)){
      setError("Patch too small");
    }else if(program->magic != 0XDADAC0DE){
      setError("Invalid patch magic");
    }else if(datasize > MAX_SYSEX_PROGRAM_SIZE){
      setError("Patch too big");
    }else{
      storage.writeResourceHeader(header, name, datasize, crc, RESOURCE_IN_MEMORY|RESOURCE_USER_PATCH|slot);
				  // FLASH_DEFAULT_FLAGS|RESOURCE_USER_PATCH|slot);
      return true;
    }
    return false;
  }

  int32_t handleFirmwareUpload(uint8_t* data, size_t length){
    size_t offset = 3;
    if(length <= offset + 5)
      return setError("Invalid SysEx package");
    size_t idx = decodeInt(data+offset);
    offset += 5;
    if(idx == 0)
      return beginFirmwareUpload(data, length, offset); // first package
    else if(packageIndex != idx)
      return setError("SysEx package out of sequence"); // out of sequence package
    else if(getLoadedSize() < getDataSize())
      return receiveFirmwarePackage(data, length, offset); // mid transfer package
    else if(getLoadedSize() == getDataSize())
      return finishFirmwareUpload(data, length, offset); // last package
    else
      return setError("Invalid SysEx size"); // wrong size
  }

  void write(uint8_t* data, size_t length){
    clear();
    setErrorStatus(NO_ERROR);
    allocateBuffer(length);
    memcpy(buffer+index, data, length);
    index += length;
    crc = crc32(data, length, 0);
    size = length;
  }
};

extern FirmwareLoader loader;

#endif // __FirmwareLoader_H__
