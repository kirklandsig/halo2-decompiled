// @flags /O2 /GL- /GX
// The world shape owner releases its shape reference and then its property array.
// The deleting destructor can also free the owner's storage.

#include "havok_shape_owner.h"

// @retail 0x30b590 deleting c_havok_world_shape_owner
