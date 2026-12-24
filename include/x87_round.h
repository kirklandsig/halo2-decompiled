/* X87_ROUND.H: x87 round-to-nearest conversion shared across subsystems */

#ifndef X87_ROUND_H
#define X87_ROUND_H

#include "unknown_11c920.h"

/* rounds as the x87 does (unknown_0259d0's fld/fistp idiom) */
static __forceinline long real_to_long(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

#endif
