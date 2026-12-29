// @flags /O2 /GL-
// The compiler generates the deleting destructor from the class in havok_physics_entity.h.
// It calls the destructor in havok_entity_lifetime.cpp and can release the storage
// with allocation tag 0x28 (k_havok_entity_allocation_tag).

#include "havok_physics_entity.h"

// @retail 0x30c0b0 deleting c_havok_physics_entity
