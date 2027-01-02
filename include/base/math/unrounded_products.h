/* Keep the squared length of a vector at the original floating-point unit's precision until the square root.
   length_sq3f returns a real. The PC version puts the sum directly in the expression.
   The sqrt macro in port/compat/math.h evaluates it in double.
   The matching build uses the ordinary functions. */

#ifndef UNROUNDED_PRODUCTS_H
#define UNROUNDED_PRODUCTS_H

#include "real_math_types.h"

#if GAME_BUILD
#define length_sq3f_unrounded(vector) \
	((vector)->i * (vector)->i + (vector)->j * (vector)->j + (vector)->k * (vector)->k)
/* The same sum with the squares added in the original order: j, k, then i. Only a build that defines
   PORT_X86_IN_C_H has this order written out. Without it the x86 port adds i, j, then k. */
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
