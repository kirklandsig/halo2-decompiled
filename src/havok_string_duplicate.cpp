// @flags /O2 /GL-
// Havok (third-party physics library): string copies and a sized block
// handed back to the allocator.
#include <string.h>
#include "physics_allocator.h"

// Copies a string into newly allocated memory.
// @retail 0x2d8e10
char *__cdecl havok_string_allocate_copy(const char *string)
{
	char *copy = (char *)havok_allocator()->allocate(strlen(string) + 1, 0x11);
	strcpy(copy, string);
	return copy;
}

#include "string_block_2d8e50.h"

// @retail 0x2d8e50
void c_havok_string_block::release()
{
	havok_allocator()->release(this, length + 0xd, 0x11);
}
