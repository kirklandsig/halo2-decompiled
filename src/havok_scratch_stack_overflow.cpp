// @flags /O2 /GL-
// Overflow stack pages save the previous four-word stack state before payload.
#include "havok_memory_pools.h"
#include "globals.h"
#include <string.h>

// @retail 0x2d7020
void *c_havok_abstract_allocator::method9(long size)
{
	long capacity = size > 0x1000 ? size : 0x1000;
	char *page = (char *)((c_havok_abstract_allocator *)g_havok_memory_allocator)->allocate16(capacity + 16, 0x12);
	memcpy(page, scratch_stack_state, sizeof(scratch_stack_state));
	char *payload = page + 16;
	scratch_stack_state[3] = (long)payload;
	scratch_stack_state[0] = (long)(payload + size);
	scratch_stack_state[1] = capacity - size;
	scratch_stack_state[2] = (long)page;
	return payload;
}

// @retail 0x2d7090
void c_havok_abstract_allocator::method10(void *block, long size)
{
	char *page = (char *)scratch_stack_state[3] - 16;
	long capacity = scratch_stack_state[1] + size + 16;
	memcpy(scratch_stack_state, page, sizeof(scratch_stack_state));
	((c_havok_abstract_allocator *)g_havok_memory_allocator)->deallocate16(page, capacity, 0x12);
}
