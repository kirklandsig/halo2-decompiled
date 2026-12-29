// @flags /O2 /GL-
// The physics library reuses the timing buffer by moving the write cursor back to the start without erasing the marks.

#include "physlib_timing_buffer.h"
#include "physlib_timing_buffer_rewind.h"

// @retail 0x2d8890
void __cdecl physlib_timing_buffer_clear()
{
	g_physlib_timing_buffer_cursor = g_physlib_timing_buffer_start;
}
