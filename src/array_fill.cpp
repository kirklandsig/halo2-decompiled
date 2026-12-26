// @flags /O2 /arch:SSE /Gr
/* Fills sixteen longs with the same value. The profile selection screen uses it to clear
   the pending file index for each row. */

#include "base_definitions.h"
#include "globals.h"
#include "array_fill.h"

// @retail 0x1630b0
void array_fill_sixteen_longs(long *values, long value)
{
	long i;

	for (i = 0; i < k_variant_player_limit; i++)
	{
		values[i] = value;
	}
}
