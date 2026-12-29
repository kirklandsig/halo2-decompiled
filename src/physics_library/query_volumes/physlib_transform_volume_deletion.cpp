// @flags /O2 /GL-
// The deleting destructor returns the transform query volume's memory to the allocator
// using the recorded allocation size and the volume tag 0x2c.
#include "physlib_transform_query_volume.h"

// @retail 0x30bc10 deleting c_contact_query_transform_volume
