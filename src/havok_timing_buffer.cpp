// @flags /O2 /GL- /GX
// A reference-counted owner manages the shared buffer for Havok timing marks.
// The 16 bytes beyond the write limit leave room for a complete timing mark when
// havok_timer_try_append tests only the starting address.
#include "havok_timing_buffer.h"

char *g_havok_timing_buffer_start;
char *g_havok_timing_buffer_cursor;
char *g_havok_timing_buffer_limit;
char *g_havok_timing_buffer_end;

// @retail 0x2d88a0
c_havok_timing_buffer_owner::~c_havok_timing_buffer_owner()
{
	g_havok_block_allocator->deallocate(g_havok_timing_buffer_start);
	g_havok_timing_buffer_start = 0;
	g_havok_timing_buffer_end = 0;
	g_havok_timing_buffer_cursor = 0;
	g_havok_timing_buffer_limit = 0;
}

// Sets the size of the shared timing buffer in bytes.
// A change discards all marks. An unchanged size preserves the write position.
// @retail 0x2d8910
void __cdecl havok_timing_buffer_set_size(long size)
{
	if (size != g_havok_timing_buffer_end - g_havok_timing_buffer_start)
	{
		g_havok_block_allocator->deallocate(g_havok_timing_buffer_start);
		g_havok_timing_buffer_start = (char *)g_havok_block_allocator->allocate(size, k_havok_timing_allocation_tag);
		g_havok_timing_buffer_cursor = g_havok_timing_buffer_start;
		g_havok_timing_buffer_end = g_havok_timing_buffer_start + size;
		g_havok_timing_buffer_limit = g_havok_timing_buffer_end - k_havok_timing_reserve_bytes;
	}
}

// @retail 0x2d8960 deleting c_havok_timing_buffer_owner
