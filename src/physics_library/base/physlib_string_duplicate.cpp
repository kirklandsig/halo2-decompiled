// @flags /O2 /GL-
// The physics library uses the same allocator for plain string copies and shared strings with a header.
#include <string.h>
#include "physics_allocator.h"
#include "physlib_string_duplicate.h"
#include "physlib_string_block.h"

enum
{
	k_physlib_string_allocation_tag = 0x11,
	k_physlib_shared_string_overhead = 0xd // The 12-byte header and the terminating zero.
};

// @retail 0x2d8e10
char *__cdecl physlib_string_allocate_copy(const char *string)
{
	char *copy = (char *)physlib_allocator()->allocate(strlen(string) + 1, k_physlib_string_allocation_tag);
	strcpy(copy, string);
	return copy;
}

// Releases the whole block when the last reference to the shared text goes away.
// @retail 0x2d8e50
void c_physlib_string_block::release()
{
	physlib_allocator()->release(this, length + k_physlib_shared_string_overhead, k_physlib_string_allocation_tag);
}
