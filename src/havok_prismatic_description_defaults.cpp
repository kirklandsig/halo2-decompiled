// @flags /O2 /GL- /GX
// The prismatic joint description table uses this initializer to build a description in supplied storage.
#include "havok_joint_types.h"
#include <new>
#include "havok_prismatic_description_defaults.h"

// Constructs a sliding joint description in the supplied storage.
// The slide axes start at zero, with travel limits of -FLT_MAX and FLT_MAX and no friction.
// @retail 0x314c80
void __cdecl havok_prismatic_description_initialize(void *storage)
{
	new (storage) s_havok_prismatic_description;
}
