// @flags /O2 /GL-
// Havok reuses the timing buffer by moving the write cursor back to the start without erasing the marks.

#include "havok_timing_buffer.h"
#include "havok_timing_buffer_rewind.h"

// @retail 0x2d8890
void __cdecl havok_timing_buffer_clear()
{
	g_havok_timing_buffer_cursor = g_havok_timing_buffer_start;
}
