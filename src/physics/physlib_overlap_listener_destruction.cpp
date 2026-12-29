// @flags /O2 /Gr /arch:SSE
/* The world boundary listener can be deleted through its world removal interface at offset 8.
   The allocator uses the size stored in the reference base to free the whole listener. */

#include "boundary_overlap_listener.h"

// @retail 0x2789b0 deleting c_physlib_overlap_listener
// @retail 0x278b30 adjustor c_physlib_overlap_listener 8
