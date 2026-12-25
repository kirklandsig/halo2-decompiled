// @flags /O2 /GL-
// Havok uses the same allocator for plain string copies and shared strings with a header.
#include <string.h>
#include "physics_allocator.h"
#include "havok_string_duplicate.h"

// @retail 0x2d8e10
char *__cdecl havok_string_allocate_copy(const char *string)
{
	char *copy = (char *)havok_allocator()->allocate(strlen(string) + 1, 0x11);
	strcpy(copy, string);
	return copy;
}

#include "havok_string_block.h"

// The shared string allocation includes a 12-byte header and one byte for the terminating zero.
// @retail 0x2d8e50
void c_havok_string_block::release()
{
	havok_allocator()->release(this, length + 0xd, 0x11);
}
