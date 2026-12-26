/* A reference-counted owner manages the shared buffer where Havok records timing marks. */

#ifndef HAVOK_TIMING_BUFFER_H
#define HAVOK_TIMING_BUFFER_H

#include "havok_referenced_objects.h"

enum
{
	k_havok_timing_allocation_tag = 0x16,
	k_havok_timing_reserve_bytes = 16,
	k_havok_timing_buffer_bytes = 2000000
};

/* The inline constructor resets these pointers before the first allocation. */
extern char *g_havok_timing_buffer_start;
extern char *g_havok_timing_buffer_cursor;
/* A mark can start only while the cursor is below this limit, 16 bytes before the end. */
extern char *g_havok_timing_buffer_limit;
extern char *g_havok_timing_buffer_end;

/* The timing service frees the shared buffer and clears all four pointers on destruction. */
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
