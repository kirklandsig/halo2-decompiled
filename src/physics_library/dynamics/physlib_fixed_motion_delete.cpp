// @flags /O2 /GL-
// Deleting a fixed motion calls its destructor out of line and returns the block
// to the physics allocator under tag 0x29.
#include "physlib_motion_accessors.h"

// @retail 0x31a710 deleting c_physlib_fixed_motion
