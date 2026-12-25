// @flags /O2 /GL-
// Havok copies bytes between blocks that do not overlap.
#include <string.h>
#include "havok_growable_array.h"
#include "havok_memory_copy.h"

// @retail 0x2d8db0
void __cdecl havok_memory_copy_bytes(void *destination, void const *source, long count)
{
    memcpy(destination, source, count);
}
