/* Provides the compiler's floating-point limits and declares the two x87 control calls the game uses.
   The game masks and clears exceptions and sets the precision with _control87 and _clearfp.
   Both calls use the C calling convention. */

#ifndef PORT_FLOAT_H
#define PORT_FLOAT_H

#include_next <float.h>
#include "port_crt.h"

PORT_EXTERN_C_BEGIN
unsigned int __cdecl _control87(unsigned int value, unsigned int mask);
unsigned int __cdecl _clearfp(void);
PORT_EXTERN_C_END

#endif /* PORT_FLOAT_H */
