// @flags /O2 /GL- /GX
// Havok (third-party physics library): a scratch buffer shared through four
// globals (start, cursor, limit 16 bytes before the end, end), owned by a
// reference-counted object.
#include "havok_timing_buffer.h"

char *g_havok_timing_buffer_start; // start
char *g_havok_timing_buffer_cursor; // cursor
char *g_havok_timing_buffer_limit; // limit
char *g_havok_timing_buffer_end; // end

// Initializes the shared timing buffer pointers and frees the buffer on destruction.
// @retail 0x2d88a0
c_havok_timing_buffer_owner::~c_havok_timing_buffer_owner()
{
	g_havok_block_allocator->release(g_havok_timing_buffer_start);
	g_havok_timing_buffer_start = 0;
	g_havok_timing_buffer_end = 0;
	g_havok_timing_buffer_cursor = 0;
	g_havok_timing_buffer_limit = 0;
}

// Replaces the buffer of the timing marks by one of another size, if the size differs.
// @retail 0x2d8910
void __cdecl havok_timing_buffer_set_size(long size)
{
	if (size != g_havok_timing_buffer_end - g_havok_timing_buffer_start)
	{
		g_havok_block_allocator->release(g_havok_timing_buffer_start);
		g_havok_timing_buffer_start = (char *)g_havok_block_allocator->allocate(size, 0x16);
		g_havok_timing_buffer_cursor = g_havok_timing_buffer_start;
		g_havok_timing_buffer_end = g_havok_timing_buffer_start + size;
		g_havok_timing_buffer_limit = g_havok_timing_buffer_end - 16;
	}
}

// @retail 0x2d8960 deleting c_havok_timing_buffer_owner
