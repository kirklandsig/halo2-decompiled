/* Provides the compiler's floating-point limits and declares the two x87 control calls the game uses.
   The game masks exceptions with _control87(0x9001f, 0x8001f) and clears pending exceptions with _clearfp().
   It sets the full control word with _control87(0x9001f, 0xfffff). In that value 0x8001f masks every exception and
   0x10000 selects 53-bit precision. _control87 replaces only the bits that mask selects. The bodies are in
   runtime/control_word.h. The game ignores both functions' return values.
   Both calls use the C calling convention.
   On ARM, _control87 updates a copy of the control word for each thread. _clearfp returns zero
   without clearing hardware exceptions. */

#ifndef PORT_FLOAT_H
#define PORT_FLOAT_H

#include_next <float.h>
#include "port_crt.h"

PORT_EXTERN_C_BEGIN
unsigned int __cdecl _control87(unsigned int value, unsigned int mask);
unsigned int __cdecl _clearfp(void);
PORT_EXTERN_C_END

#endif /* PORT_FLOAT_H */
