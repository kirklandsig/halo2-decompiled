// @flags /O2 /GL- /GX
// Havok (third-party physics library): building the empty settings of the deactivator that never lets a body
// sleep.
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
