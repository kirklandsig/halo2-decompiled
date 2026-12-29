// @flags /O2 /GL-
// The compiler generates the deleting destructor from the class in physlib_entity.h.
// It calls the destructor in physlib_entity_lifetime.cpp and can release the storage
// with allocation tag 0x28 (k_physlib_entity_allocation_tag).

#include "physlib_entity.h"

// @retail 0x30c0b0 deleting c_physlib_entity
