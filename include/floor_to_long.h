/* Rounds a real down to a long, for the files that expand real_floored_to_long in place. */

#ifndef FLOOR_TO_LONG_H
#define FLOOR_TO_LONG_H

#include "base_definitions.h"
#include "globals.h"

/* Returns the greatest integer no greater than value. The result must fit in a signed 32-bit integer.
   Truncates toward zero and subtracts one for a negative value with a fractional part. */
__forceinline long floor_to_long_inline(real value)
{
	__asm {
		movss xmm0, value
		cvttss2si eax, xmm0
		cvtsi2ss xmm1, eax
		cmpneqss xmm1, xmm0
		cmpltss xmm0, g_math_real_zero
		andps xmm0, xmm1
		movmskps ecx, xmm0
		sub eax, ecx
	}
}

#endif
