// @flags /O2 /GL- /GX
// The type registry uses this callback to construct the empty description of the shared deactivator,
// which keeps bodies awake.
#include "physlib_contact_constraint_sizes.h"
#include "physlib_deactivator_description.h"
#include <new>
#include "physlib_shared_deactivator_defaults.h"

// Constructs the shared deactivator's empty description in storage supplied by the caller.
// src/physics_library/base/physlib_class_descriptors.cpp registers this callback.
// @retail 0x31c4b0
void __cdecl physlib_shared_deactivator_init_description(void *storage)
{
	new (storage) s_physlib_shared_deactivator_description;
}
