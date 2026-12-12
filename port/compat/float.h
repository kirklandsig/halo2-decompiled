/* port/compat/float.h: the compiler's own <float.h> (FLT_MAX and the other
   limits; it declares no functions), plus the two floating-point control
   calls the game makes through the console's <float.h>, __cdecl (see
   port_crt.h). The game masks the x87 unit's exceptions with
   _control87(0x9001f, 0x8001f), clears pending ones with _clearfp(), and
   sets the whole control word with _control87(0x9001f, 0xfffff); neither
   result is used. The port's runtime defines both. */

#ifndef PORT_FLOAT_H
#define PORT_FLOAT_H

#include_next <float.h>
#include "port_crt.h"

PORT_EXTERN_C_BEGIN
unsigned int __cdecl _control87(unsigned int value, unsigned int mask);
unsigned int __cdecl _clearfp(void);
PORT_EXTERN_C_END

#endif /* PORT_FLOAT_H */
