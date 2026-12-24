// @flags /O2 /GL- /GX
// The prismatic joint description table uses this initializer to build a description in supplied storage.
#include "havok_joint_types.h"
#include <new>

// The table can pass a null storage pointer.
// @retail 0x314c80
void __cdecl havok_prismatic_description_initialize(void *storage)
{
	new (storage) c_component_joint_snapshot_5;
}
