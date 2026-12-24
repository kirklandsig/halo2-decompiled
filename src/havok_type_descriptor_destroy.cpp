// @flags /O2 /GL- /GX
// A Havok type descriptor needs only the cleanup its base class provides.
// Deleting the descriptor returns its block to the allocator with tag 0x19.
#include "havok_type_descriptor.h"

// @retail 0x2d97a0 deleting c_havok_type_descriptor
