// @flags /O2 /GL- /GX
// The shared deactivator keeps bodies awake and has no settings of its own.
#include "havok_contact_constraint_sizes.h"
#include "havok_deactivator_description.h"
#include <new>
#include "havok_shared_deactivator_defaults.h"

// The shared deactivator registers this callback in src/havok_class_descriptors.cpp to construct
// its settings in caller-supplied storage.
// @retail 0x31c4b0
void __cdecl havok_shared_deactivator_init_description(void *storage)
{
	new (storage) s_havok_shared_deactivator_description;
}
