// @flags /O2 /GL- /GX
// The deleting destructor frees the swept shape with allocation tag 0x22 after releasing the child.
#include "havok_swept_shape.h"

// @retail 0x2dbf90 deleting c_havok_swept_shape
