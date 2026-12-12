/* Host test stand-in for Source/ProgramManager.h: records what FirmwareLoader.hpp calls */
#ifndef __ProgramManager_H__
#define __ProgramManager_H__
#include <stdint.h>
#include <string.h>
struct ProgramVector;
#include "ProgramHeader.h"
#include "ResourceHeader.h"
#define RESOURCE_USER_PATCH 0x0200
#define RESOURCE_IN_MEMORY  0x1000
struct ProgramManagerStub {
  int exits = 0;
  bool flashWritePending = false;
  void exitProgram(bool){ exits++; }
  bool isFlashWritePending(){ return flashWritePending; }
};
extern ProgramManagerStub program;
struct StorageStub {
  char name[17] = {};
  void writeResourceHeader(ResourceHeader* header, const char* n, size_t size, uint32_t crc, uint32_t flags){
    strncpy(name, n, 16);
    strncpy(header->name, n, sizeof(header->name));
    header->size = size; header->checksum = crc; header->flags = flags;
  }
};
extern StorageStub storage;
#endif
