// @flags /O2 /GL-
// Havok extends its scratch stack with pages that save the previous four words of stack state.
#include "havok_memory_pools.h"
#include "globals.h"
#include <string.h>

// The first allocation follows the 16-byte header. Each page holds at least 4096 bytes of data.
// @retail 0x2d7020
void *c_havok_abstract_allocator::allocate_stack_overflow(long size)
{
	long capacity = size > 0x1000 ? size : 0x1000;
	char *page = (char *)((c_havok_abstract_allocator *)g_havok_memory_allocator)->allocate_block(capacity + 16, 0x12);
	memcpy(page, scratch_stack_state, sizeof(scratch_stack_state));
	char *payload = page + 16;
	scratch_stack_state[3] = (long)payload;
	scratch_stack_state[0] = (long)(payload + size);
	scratch_stack_state[1] = capacity - size;
	scratch_stack_state[2] = (long)page;
	return payload;
}

// When the first allocation is released, the stack state identifies the page even without the block pointer.
// @retail 0x2d7090
void c_havok_abstract_allocator::release_stack_overflow(void *block, long size)
{
	char *page = (char *)scratch_stack_state[3] - 16;
	long page_bytes = scratch_stack_state[1] + size + 16;
	memcpy(scratch_stack_state, page, sizeof(scratch_stack_state));
	((c_havok_abstract_allocator *)g_havok_memory_allocator)->release_block(page, page_bytes, 0x12);
}
