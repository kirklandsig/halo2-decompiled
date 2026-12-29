// @flags /O2 /GL- /GX
// The compiler generates the deleting destructor from the class in physlib_swept_shape.h.
// It calls the destructor in physlib_swept_shape_destroy.cpp to release the child, then frees the block
// with k_physlib_shape_memory_tag (0x22) if requested.
#include "physlib_swept_shape.h"

// @retail 0x2dbf90 deleting c_physlib_swept_shape
