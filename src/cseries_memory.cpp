// @flags /O2 /arch:SSE /Gr
/* The comparison of two blocks of memory: 0 if they are equal, else the sign tells which is greater. It has a
   file of its own to match the original's code, which works out the sign even where a caller only asks
   whether the blocks are equal. */

#include "base_definitions.h"
#include <string.h>
#include "cseries_memory.h"

long memory_compare_blocks(void const *a, void const *b, long size)
{
	return memcmp(a, b, size);
}
