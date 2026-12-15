#ifndef __ProgramManager_H__
#define __ProgramManager_H__

#include <inttypes.h>
#include "PatchDefinition.hpp"
#include "ProgramVector.h"
#include "Owl.h"

extern "C" {
  void updateProgramVector(ProgramVector* pv, PatchDefinition* def);
  void onProgramReady(void);
  void onProgramStatus(ProgramVectorAudioStatus status);
  void onResourceUpdate(void);
  void onAudioReady(void);
  void audioCallback(int32_t* rx, int32_t* tx, uint16_t size);
}

class ProgramManager {
private:
  uint8_t patchindex = 0;
  volatile bool flashWritePending = false;
  void notifyManager(uint32_t ulValue);
  void notifyManagerFromISR(uint32_t ulValue);
public:
  ProgramManager();

  void loadProgram(uint8_t index);
  void loadStaticProgram(PatchDefinition* def);
  void loadDynamicProgram(ResourceHeader* header);
  void loadDynamicProgram(void* address, uint32_t length);
  void startManager();
  void runManager();
  void startProgram(bool isr);
  void exitProgram(bool isr); /* ask the manager task to stop the program */
  void resetProgram(bool isr); /* exit and restart program */
  void startProgramChange(bool isr);

  uint32_t getProgramStackUsed();
  uint32_t getProgramStackAllocation();
  uint32_t getManagerStackUsed();
  uint32_t getManagerStackAllocation();
  uint32_t getFreeHeapSize();

  void sendResource(Resource* resource);
  void eraseFromFlash(uint8_t sector);
  void saveToFlash(uint8_t sector, void* address, uint32_t length);
  /* true from saveToFlash until the flash task is done reading the data */
  bool isFlashWritePending(){
    return flashWritePending;
  }
  void setFlashWritePending(bool pending){
    flashWritePending = pending;
  }

  uint32_t getCyclesPerBlock();
  /** audio blocks missed by the running patch since it started */
  uint32_t getAudioOverruns();
  uint32_t getHeapMemoryUsed();
  uint8_t getProgramIndex();
  bool isProgramRunning();
  void resetProgramIndex(){
    patchindex = 0;
  }
private:
  void updateProgramIndex(uint8_t index);
};

extern ProgramManager program;

#endif // __ProgramManager_H__
