// @flags /O2 /arch:SSE /Gr
/* Fills sixteen longs with the same value. The profile selection screen uses it to clear
   the pending file index for each row. */

#include "base_definitions.h"
#include "array_fill.h"

enum { k_array_fill_long_count = 16 };

// Sets all sixteen entries to value.
// @retail 0x1630b0
void array_fill_sixteen_longs(long *values, long value)
{
	long i;

	for (i = 0; i < k_array_fill_long_count; i++)
	{
		values[i] = value;
	}
}
