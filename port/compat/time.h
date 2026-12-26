/* The game calls time(NULL) for timestamps and random seeds. Its time_t
   is 32 bits, so it uses only the return value. A 64-bit host would write
   eight bytes through a non-null pointer. Both Windows libraries export
   _time32, with an extra leading underscore in the COFF symbol. */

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
