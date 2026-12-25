// A reference-counted owner manages the shared buffer where Havok records timing marks.

#ifndef HAVOK_TIMING_BUFFER_H
#define HAVOK_TIMING_BUFFER_H
#include "havok_referenced_objects.h"

extern char *g_havok_timing_buffer_start;
extern char *g_havok_timing_buffer_cursor;
// The limit sits 16 bytes before the end so the last mark fits.
extern char *g_havok_timing_buffer_limit;
extern char *g_havok_timing_buffer_end;

class c_havok_timing_buffer_owner : public c_havok_referenced_object
{
public:
	REFERENCED_NEW_2D88A0(0x16)

	c_havok_timing_buffer_owner()
	{
		g_havok_timing_buffer_start = 0;
		g_havok_timing_buffer_end = 0;
		g_havok_timing_buffer_cursor = 0;
		g_havok_timing_buffer_limit = 0;
	}
	~c_havok_timing_buffer_owner();
};

/* Changing the size in bytes discards all marks. An unchanged size preserves the write position. */
void __cdecl havok_timing_buffer_set_size(long size);

#endif
