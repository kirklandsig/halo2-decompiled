// @flags /O2 /GL-
// The physics library copies bytes between blocks that do not overlap.
#include <string.h>
#include "physlib_growable_array.h"
#include "physlib_memory_copy.h"

// @retail 0x2d8db0
void __cdecl physlib_memory_copy_bytes(void *destination, void const *source, long count)
{
	memcpy(destination, source, count);
}
