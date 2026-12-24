// @flags /O2 /GL-
// Havok (third-party physics library): copies one library setting over another.

#include "havok_timing_buffer.h"

// Sets the write position of the timing marks back to the start of their buffer.
// @retail 0x2d8890
void __cdecl havok_timing_buffer_clear()
{
	g_havok_timing_buffer_cursor = g_havok_timing_buffer_start;
}
