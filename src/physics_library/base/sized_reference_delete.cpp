// @flags /O2 /arch:SSE /Gr
/* The deleting destructor of c_sized_reference_base, the base of the physics library's reference counted
   objects that know their own size. It gives the object back to g_physlib_memory_allocator with the size in
   size_and_flags. Its code comes from the class in physlib_sized_reference.h. */

#include "physlib_sized_reference.h"

// @retail 0xa9ef0 deleting c_sized_reference_base
