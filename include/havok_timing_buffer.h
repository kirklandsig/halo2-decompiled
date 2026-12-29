/* A reference-counted owner manages the shared buffer where Havok records timing marks.
   A mark begins with the address of a label, and most add a time stamp. havok_timer_marks.h describes and
   writes those. havok_timing_stream_save.cpp knows the other kinds. */

#ifndef HAVOK_TIMING_BUFFER_H
#define HAVOK_TIMING_BUFFER_H

#include "havok_referenced_objects.h"

enum
{
	k_havok_timing_allocation_tag = 0x16,
	k_havok_timing_reserve_bytes = 16,
	k_havok_timing_buffer_bytes = 2000000
};

/* The start of the buffer and the place where the next mark goes.
   The inline constructor resets all four pointers before the first allocation. */
extern char *g_havok_timing_buffer_start;
extern char *g_havok_timing_buffer_cursor;
/* A mark can start only while the cursor is below this limit, 16 bytes before the end. */
extern char *g_havok_timing_buffer_limit;
extern char *g_havok_timing_buffer_end;

/* The owner frees the shared buffer and clears all four pointers on destruction. */
class c_havok_timing_buffer_owner : public c_havok_referenced_object
{
public:
	HAVOK_REFERENCED_NEW(k_havok_timing_allocation_tag)

	c_havok_timing_buffer_owner()
	{
		g_havok_timing_buffer_start = 0;
		g_havok_timing_buffer_end = 0;
		g_havok_timing_buffer_cursor = 0;
		g_havok_timing_buffer_limit = 0;
	}
	~c_havok_timing_buffer_owner();
};

/* Sets the size of the shared timing buffer in bytes.
   A change discards all marks. An unchanged size preserves the write position. */
void __cdecl havok_timing_buffer_set_size(long size);

#endif
