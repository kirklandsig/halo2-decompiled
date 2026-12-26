/* Use the compiler's floating-point limits and the port's control calls.
   The game masks and clears x87 exceptions and sets the precision with
   _control87 and _clearfp. Both calls use the C calling convention. */

#ifndef PORT_FLOAT_H
#define PORT_FLOAT_H

#include_next <float.h>
#include "port_crt.h"

PORT_EXTERN_C_BEGIN
unsigned int __cdecl _control87(unsigned int value, unsigned int mask);
unsigned int __cdecl _clearfp(void);
PORT_EXTERN_C_END

#endif /* PORT_FLOAT_H */
