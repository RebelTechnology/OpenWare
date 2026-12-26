#include "errorhandlers.h"
#include "device.h"
#include "Owl.h"
#include <string.h>
#ifdef STM32H7xx
#include "main.h"
#endif

#ifdef DEBUG
#include <stdio.h>
#endif

volatile int8_t errorcode = 0;
const char* errormsg = 0;

void error(int8_t code, const char* reason){
  setErrorMessage(code, reason);
  /* assert_param(0); */
  if(code != NO_ERROR)
    onError(code, reason);
#ifdef DEBUG
  // assuming semihosting enabled
  if(reason != NULL)
    printf("ERROR: %s\n", reason);
#endif
}

int8_t getErrorStatus(){
  return errorcode;
}

const char* getErrorMessage(){
  return errormsg;
}

void setErrorStatus(int8_t err){
  if(errorcode == NO_ERROR || err == NO_ERROR)
    errorcode = err;
}

void setErrorMessage(int8_t err, const char* msg){
  if(errorcode == NO_ERROR || err == NO_ERROR){
    errorcode = err;
    errormsg = msg;
  }
}

void programCrashed(void); // ProgramManager.cpp

/* Report a crash and reset: a patch that was running won't be started again */
static void crash(int8_t code){
  if(code != NO_ERROR)
    errorcode = code;
  programCrashed();
  assert_failed(0, 0);
}

/* configASSERT() hook, from FreeRTOSConfig.h: any context, including ISRs.
 * Masks all interrupts, reports "Assert <file>:<line>" through error() (error
 * status and message, and a red status LED on devices that have one), then
 * halts until the watchdog resets the device. */
void vAssertCalled(const char* file, int line){
  __disable_irq();
  static char msg[32];
  char digits[12];
  char* d = digits + sizeof(digits);
  *--d = '\0';
  do{
    *--d = '0' + line % 10;
    line /= 10;
  }while(line > 0 && d > digits);
  const char* name = strrchr(file, '/');
  name = name ? name+1 : file;
  strlcpy(msg, "Assert ", sizeof(msg));
  strlcat(msg, name, sizeof(msg));
  strlcat(msg, ":", sizeof(msg));
  strlcat(msg, d, sizeof(msg));
  setErrorStatus(NO_ERROR); // report this one, not an earlier error
  error(RUNTIME_ERROR, msg);
#ifdef DEBUG
  __asm__("BKPT");
#endif
  programCrashed();
  for(;;);
}

/* exception handlers - so we know what's failing */
void NMI_Handler(void){
  crash(NMI_ERROR);
}

#ifdef STM32H7xx
/* Last fault, for programFault() and the debugger */
volatile int8_t fault_code;
volatile uint32_t fault_status;  // CFSR
volatile uint32_t fault_address; // MMFAR or BFAR, if valid
volatile uint32_t fault_pc;      // stacked PC
volatile uint8_t fault_address_valid;

/* faults taken while (un)stacking an exception frame: the frame can't be read */
#define FAULT_STACK_ERRORS (SCB_CFSR_MSTKERR_Msk | SCB_CFSR_MUNSTKERR_Msk | \
                            SCB_CFSR_MLSPERR_Msk | SCB_CFSR_STKERR_Msk |    \
                            SCB_CFSR_UNSTKERR_Msk | SCB_CFSR_LSPERR_Msk)

int isProgramStack(const uint32_t* sp); // ProgramManager.cpp
void programFault(void);                 // ProgramManager.cpp

/* Called by the fault handlers below with the stacked exception frame (r0-r3,
   r12, lr, pc, xpsr) and EXC_RETURN. A fault in the patch, i.e. in the program
   task, in thread mode and not in a critical section, returns into
   programFault(), which stops the patch and reports the fault. Any other fault
   resets the device, as before. */
void fault_handler(uint32_t* frame, uint32_t exc_return, int8_t code){
  uint32_t cfsr = SCB->CFSR;
  fault_code = code;
  fault_status = cfsr;
  fault_address_valid = 1;
  if(cfsr & SCB_CFSR_MMARVALID_Msk)
    fault_address = SCB->MMFAR;
  else if(cfsr & SCB_CFSR_BFARVALID_Msk)
    fault_address = SCB->BFAR;
  else
    fault_address_valid = 0;
  if((cfsr & FAULT_STACK_ERRORS) == 0){
    fault_pc = frame[6];
    if(code != HARDFAULT_ERROR &&
       (exc_return & 0x0c) == 0x0c && // thread mode, process stack
       __get_BASEPRI() == 0 && isProgramStack(frame)){
      frame[6] = (uint32_t)programFault & ~1UL;
      // Thumb state, no IT block; keep the stack alignment bit
      frame[7] = (frame[7] & (1UL << 9)) | (1UL << 24);
      SCB->CFSR = cfsr; // clear the fault status bits
      __DSB();
      return;
    }
  }
  crash(code);
}

/* pass the active stack pointer, the frame, and EXC_RETURN to fault_handler */
#define FAULT_ENTRY(name, code)			\
  __attribute__((naked)) void name(void){	\
    __asm volatile("tst   lr, #4\n"		\
		   "ite   eq\n"			\
		   "mrseq r0, msp\n"		\
		   "mrsne r0, psp\n"		\
		   "mov   r1, lr\n"		\
		   "movs  r2, #%c0\n"		\
		   "b     fault_handler\n"	\
		   : : "i" (code));		\
  }

FAULT_ENTRY(MemManage_Handler, MEM_ERROR)
FAULT_ENTRY(BusFault_Handler, BUS_ERROR)
FAULT_ENTRY(UsageFault_Handler, USAGE_ERROR)
FAULT_ENTRY(HardFault_Handler, HARDFAULT_ERROR)

#else /* STM32H7xx */

void MemManage_Handler(void){ 
  crash(MEM_ERROR);
}

void BusFault_Handler(void){ 
  crash(BUS_ERROR);
}

void UsageFault_Handler(void){ 
  crash(USAGE_ERROR);
}

void HardFault_Handler(void){
  crash(HARDFAULT_ERROR);
}

#endif /* STM32H7xx */

void DebugMon_Handler(void){ 
  for(;;);
}

/* defined by FreeRTOS
void SVC_Handler(void){ 
  for(;;);
}

void PendSV_Handler(void){ 
  for(;;);
}
*/

void WWDG_IRQHandler(void) {
  crash(NO_ERROR);
}

void PVD_IRQHandler(void) {
  crash(NO_ERROR);
}

void FPU_IRQHandler(void){
  crash(NO_ERROR);
}
