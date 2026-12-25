/* port/compat/time.h: the calendar time the game reads (time(NULL), used as
   a random seed), __cdecl (see port_crt.h). time_t is 32 bits, as on the
   console and in the 32-bit host's C library. The game never gives an address
   for the answer: a 64-bit host's library would write 8 bytes there.

   Today's Windows C library (ucrtbase.dll) exports no function named time:
   its 32-bit time is _time32 (the older msvcrt.dll has both). So on a
   Windows target the game's time links to that name (the label is the COFF
   symbol, with its leading underscore); the game still calls it time. */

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
