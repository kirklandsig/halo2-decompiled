// @flags /O2 /GL-
// Havok (third-party physics library): creates the scratch buffer's owner.
#include "havok_timing_buffer.h"

// Creates the object that frees the buffer of the timing marks at the end.
// @retail 0x2d8990
c_havok_timing_buffer_owner *__cdecl havok_timing_buffer_owner_create()
{
	return new c_havok_timing_buffer_owner();
}
