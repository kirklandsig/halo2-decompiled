/* The squared length of a vector as the original's float unit holds it before a root is taken of it. length_sq3f gives a
   real, and another compiler rounds the sum to one. So the PC version has the sum itself in the expression, where the
   port's rounding rules find it (port/compat/docs/float_rounding.md). The matching build has the plain functions. */

#ifndef UNROUNDED_PRODUCTS_H
#define UNROUNDED_PRODUCTS_H

#include "real_math_types.h"

#if GAME_BUILD
#define length_sq3f_unrounded(vector) \
	((vector)->i * (vector)->i + (vector)->j * (vector)->j + (vector)->k * (vector)->k)
/* The same with the first square added last, as the original does. Those rules see to it on an x86. */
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
