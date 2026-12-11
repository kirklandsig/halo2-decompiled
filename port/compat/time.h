/* port/compat/time.h: the calendar time the game reads (time(NULL), used as
   a random seed), __cdecl (see port_crt.h). time_t is 32 bits, as on the
   console and in the 32-bit host's C library. */

#ifndef PORT_TIME_H
#define PORT_TIME_H

#include "port_crt.h"

typedef long time_t;

PORT_EXTERN_C_BEGIN
time_t __cdecl time(time_t *now);
PORT_EXTERN_C_END

#endif /* PORT_TIME_H */
