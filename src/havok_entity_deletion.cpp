// @flags /O2 /GL-
// The deleting destructor returns the physics entity's memory with allocation tag 0x28.

#include "havok_tagged_objects.h"

// @retail 0x30c0b0 deleting c_havok_physics_entity
