// @flags /O2 /GL- /GX
// This file marks the deleting destructor that the compiler generates for c_havok_type_descriptor.
// Only the base class needs cleanup. Deletion returns the block to the allocator
// with k_havok_type_descriptor_tag.
#include "havok_type_descriptor.h"

// @retail 0x2d97a0 deleting c_havok_type_descriptor
