// @flags /O2 /GL-
// Havok (third-party physics library): creates the scratch buffer's owner.
#include "scratch_2d88a0.h"

// Creates the object that frees the buffer of the timing marks at the end.
// @retail 0x2d8990
c_havok_timing_buffer_owner *__cdecl havok_timing_buffer_owner_create()
{
	return new c_havok_timing_buffer_owner();
}
