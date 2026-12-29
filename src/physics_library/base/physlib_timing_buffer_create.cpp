// @flags /O2 /GL-
// This factory creates the reference-counted object that frees the shared timing buffer on destruction.
// Construction clears all four shared buffer pointers.
#include "physlib_timing_buffer.h"

// @retail 0x2d8990
c_physlib_timing_buffer_owner *__cdecl physlib_timing_buffer_owner_create()
{
	return new c_physlib_timing_buffer_owner();
}
