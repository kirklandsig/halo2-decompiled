// @flags /O2 /GL-
// Havok (third-party physics library): copies a block of bytes that may
// overlap its destination, through the C library.
#include <string.h>
#include "havok_string_operations.h"

// Copies a block of bytes that may overlap its destination.
// @retail 0x2d8dd0
void __cdecl havok_memory_move_bytes(void *destination, void const *source, unsigned int count)
{
	memmove(destination, source, count);
}
