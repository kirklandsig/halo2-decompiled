/* Keep the squared length of a vector at the original floating-point unit's precision until the square root.
   length_sq3f returns a real. Another compiler rounds the sum to that type, a float, before taking the root.
   The PC version puts the sum directly in the expression so the port's rounding rules can find it
   (port/compat/docs/float_rounding.md). The matching build uses the ordinary functions. */

#ifndef UNROUNDED_PRODUCTS_H
#define UNROUNDED_PRODUCTS_H

#include "real_math_types.h"

#if GAME_BUILD
#define length_sq3f_unrounded(vector) \
	((vector)->i * (vector)->i + (vector)->j * (vector)->j + (vector)->k * (vector)->k)
/* Add the squares in the original order, j, k, then i, when PORT_X86_IN_C_H is defined.
   Otherwise use the ordinary expression. The port's rounding rules handle the order on x86. */
#ifdef PORT_X86_IN_C_H
#define length_sq3f_unrounded_jki(vector) \
	((vector)->j * (vector)->j + (vector)->k * (vector)->k + (vector)->i * (vector)->i)
#else
#define length_sq3f_unrounded_jki(vector) length_sq3f_unrounded(vector)
#endif
#else
#define length_sq3f_unrounded(vector) length_sq3f(vector)
#define length_sq3f_unrounded_jki(vector) length_sq3f(vector)
#endif

#endif
