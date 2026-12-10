/* port/compat/float.h: the host's <float.h>, plus the two floating-point
   control calls the game makes through Microsoft's <float.h>. The game sets
   the x87 control word with _control87(0x9001f, mask) and clears pending
   exceptions with _clearfp() before its physics and rendering code; neither
   result is used. The port's runtime defines them (the values are
   Microsoft's encoding of the control word, which that runtime translates). */

#ifndef PORT_FLOAT_H
#define PORT_FLOAT_H

#include_next <float.h>

#ifdef __cplusplus
extern "C" {
#endif
unsigned int _control87(unsigned int value, unsigned int mask);
unsigned int _clearfp(void);
#ifdef __cplusplus
}
#endif

#endif /* PORT_FLOAT_H */
