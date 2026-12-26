// @flags /O2 /arch:SSE /Gr
/* Compares two blocks of memory. Zero means equal, negative means left is smaller, positive means left is greater. It
   has a file of its own to match the original's code, which works out the sign even where a caller only asks whether
   the blocks are equal. */

#include <string.h>
#include "cseries_memory.h"

long memory_compare_blocks(void const *left, void const *right, long byte_count)
{
	return memcmp(left, right, byte_count);
}
