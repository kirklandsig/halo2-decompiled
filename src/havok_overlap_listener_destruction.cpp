// @flags /O2 /Gr /arch:SSE
/* The world boundary listener can be deleted through its world removal interface at offset 8.
   The reference base and removal interface have virtual tables at 0x452c30 and 0x45a77c respectively.
   The allocator uses the size stored in the reference base to free the whole listener. */

#include "boundary_overlap_listener.h"

// @retail 0x2789b0 deleting c_havok_overlap_listener
// @retail 0x278b30 adjustor c_havok_overlap_listener 8
