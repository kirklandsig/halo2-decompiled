#ifndef HAVOK_TIMING_BUFFER_H
#define HAVOK_TIMING_BUFFER_H
// Havok (third-party physics library): a scratch buffer shared through four
// globals, owned by a reference-counted object.
#include "havok_referenced_objects.h"

extern char *g_havok_timing_buffer_start; // start
extern char *g_havok_timing_buffer_cursor; // cursor
extern char *g_havok_timing_buffer_limit; // limit, 16 bytes before the end
extern char *g_havok_timing_buffer_end; // end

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

#endif
