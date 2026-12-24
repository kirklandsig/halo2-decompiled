// @flags /O2 /GL-
// Havok uses the C library to copy bytes safely even when the blocks overlap.
#include <string.h>
#include "havok_string_operations.h"

// @retail 0x2d8dd0
void __cdecl havok_memory_move_bytes(void *destination, void const *source, unsigned int count)
{
	memmove(destination, source, count);
}
