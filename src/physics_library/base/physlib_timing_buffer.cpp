// @flags /O2 /GL- /GX
// A reference-counted owner manages the shared buffer for the physics library's timing marks. The
// 16 bytes beyond the write limit leave room for a complete timing mark when
// physlib_timer_try_append tests only the starting address.
#include "physlib_timing_buffer.h"

char *g_physlib_timing_buffer_start;
char *g_physlib_timing_buffer_cursor;
char *g_physlib_timing_buffer_limit;
char *g_physlib_timing_buffer_end;

// @retail 0x2d88a0
c_physlib_timing_buffer_owner::~c_physlib_timing_buffer_owner()
{
	g_physlib_block_allocator->deallocate(g_physlib_timing_buffer_start);
	g_physlib_timing_buffer_start = 0;
	g_physlib_timing_buffer_end = 0;
	g_physlib_timing_buffer_cursor = 0;
	g_physlib_timing_buffer_limit = 0;
}

// Sets the size of the shared timing buffer in bytes.
// A change discards all marks. An unchanged size preserves the write position.
// @retail 0x2d8910
void __cdecl physlib_timing_buffer_set_size(long size)
{
	if (size != g_physlib_timing_buffer_end - g_physlib_timing_buffer_start)
	{
		g_physlib_block_allocator->deallocate(g_physlib_timing_buffer_start);
		g_physlib_timing_buffer_start = (char *)g_physlib_block_allocator->allocate(size,
			k_physlib_timing_allocation_tag);
		g_physlib_timing_buffer_cursor = g_physlib_timing_buffer_start;
		g_physlib_timing_buffer_end = g_physlib_timing_buffer_start + size;
		g_physlib_timing_buffer_limit = g_physlib_timing_buffer_end - k_physlib_timing_reserve_bytes;
	}
}

// @retail 0x2d8960 deleting c_physlib_timing_buffer_owner
