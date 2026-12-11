/* Host test stand-in for Source/errorhandlers.h */
#ifndef __ERRORHANDLERS_H
#define __ERRORHANDLERS_H
#include <stdint.h>
#define NO_ERROR 0x00
#define PROGRAM_ERROR 0x60
void error(int8_t code, const char* reason);
void setErrorStatus(int8_t err);
#endif
