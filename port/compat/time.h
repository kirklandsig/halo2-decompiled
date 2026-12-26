/* Declares the game's calendar time function for timestamps and random seeds.
   The game passes NULL so a wider host time_t cannot overwrite its 32-bit time_t.
   Both Windows libraries export _time32 as __time32 in COFF.
   Unlike msvcrt.dll, ucrtbase.dll exports no function named time. */

#ifndef PORT_TIME_H
#define PORT_TIME_H

#include "port_crt.h"

typedef long time_t;

#if defined(__ELF__)
#define PORT_TIME_NAME
#else
#define PORT_TIME_NAME __asm__("__time32")
#endif

PORT_EXTERN_C_BEGIN
time_t __cdecl time(time_t *now) PORT_TIME_NAME;
PORT_EXTERN_C_END

#endif /* PORT_TIME_H */
