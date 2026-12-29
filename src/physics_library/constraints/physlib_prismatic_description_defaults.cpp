// @flags /O2 /GL- /GX
// The prismatic joint's callback table in physlib_class_descriptors.cpp uses this initializer
// to construct a default joint description in supplied storage.
#include "physlib_joint_types.h"
#include <new>
#include "physlib_prismatic_description_defaults.h"

// Constructs a sliding joint description in the supplied storage.
// The slide axes start at zero, with travel limits of -FLT_MAX and FLT_MAX and no friction.
// @retail 0x314c80
void __cdecl physlib_prismatic_description_initialize(void *storage)
{
	new (storage) s_physlib_prismatic_description;
}
