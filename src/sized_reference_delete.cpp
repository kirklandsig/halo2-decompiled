// @flags /O2 /arch:SSE /Gr
/* SIZED_REFERENCE_DELETE.CPP: the deleting destructor of the sized
   reference base (vtable 0x452c30) that frees itself to the allocator at
   g_havok_memory_allocator with the size it keeps in its first word; the same layout as
   the base in src/simulation_object_correction_choice.cpp. (src/simulation_object_motion.cpp holds other
   functions.) */

#include "havok_sized_reference.h"

// @retail 0xa9ef0 deleting c_sized_reference_base
