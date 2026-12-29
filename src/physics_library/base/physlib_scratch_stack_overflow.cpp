// @flags /O2 /GL-
// The physics library extends its scratch stack with pages that save the previous four words of
// stack state. The scratch stack holds short-lived memory that is released in reverse order.
#include "physlib_memory_pools.h"
#include "physlib_referenced_objects.h"
#include "globals.h"
#include <string.h>

// The header of a page holds the saved stack state.
#define k_overflow_page_header_bytes 16
#define k_overflow_page_minimum_bytes 0x1000
// Overflow pages are allocated under the same tag as arrays.
#define k_overflow_page_allocation_tag k_physlib_array_block_tag

// Starts a new page when a request does not fit on the current one, and returns the page's first allocation.
// The first allocation follows the 16-byte header. Each page holds at least 4096 bytes of data.
// @retail 0x2d7020
void *c_physlib_abstract_allocator::allocate_stack_overflow(long size)
{
	long capacity = size > k_overflow_page_minimum_bytes ? size : k_overflow_page_minimum_bytes;
	char *page = (char *)((c_physlib_abstract_allocator *)g_physlib_memory_allocator)->allocate_block(
		capacity + k_overflow_page_header_bytes, k_overflow_page_allocation_tag);
	memcpy(page, scratch_stack_state, sizeof(scratch_stack_state));
	char *payload = page + k_overflow_page_header_bytes;
	scratch_stack_state[k_physlib_overflow_payload_index] = (long)payload;
	scratch_stack_state[k_physlib_stack_cursor_index] = (long)(payload + size);
	scratch_stack_state[k_physlib_stack_free_index] = capacity - size;
	scratch_stack_state[k_physlib_overflow_page_index] = (long)page;
	return payload;
}

// Restores the stack state from before the page and frees the page.
// The page's first allocation must be released last and with its original size, which gives the size of the page.
// The stack state identifies the page, so the block pointer goes unused.
// @retail 0x2d7090
void c_physlib_abstract_allocator::release_stack_overflow(void *block, long size)
{
	char *page = (char *)scratch_stack_state[k_physlib_overflow_payload_index] - k_overflow_page_header_bytes;
	long page_bytes = scratch_stack_state[k_physlib_stack_free_index] + size + k_overflow_page_header_bytes;
	memcpy(scratch_stack_state, page, sizeof(scratch_stack_state));
	((c_physlib_abstract_allocator *)g_physlib_memory_allocator)->release_block(page, page_bytes, k_overflow_page_allocation_tag);
}
