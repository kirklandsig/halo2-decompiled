/* The conversion from real to long that rounds instead of truncating. */

#ifndef X87_ROUND_H
#define X87_ROUND_H

#include "base_definitions.h"

/* Rounds with the floating point unit's current rounding mode. A plain cast would drop the fraction. */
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
