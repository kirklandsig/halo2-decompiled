// @flags /O2 /Gr /arch:SSE
/* HAVOK_OVERLAP_LISTENER_DESTRUCTION.CPP: the deleting destructor of an object made of the
   sized reference base (vtable 0x452c30, freed to the allocator at
   g_havok_memory_allocator with the size in its first word) and a second interface base
   at +8 (vtable 0x45a77c) */

#include "boundary_overlap_listener.h"

// @retail 0x2789b0 deleting c_havok_overlap_listener
// @retail 0x278b30 adjustor c_havok_overlap_listener 8
