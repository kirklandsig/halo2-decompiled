// @flags /O2 /GL- /GX
// Havok (third-party physics library): building the empty settings of the deactivator that never lets a body
// sleep.
#include "havok_constraint_aggregate.h"
#include <new>

// Builds the settings in the given storage, which may be null. src/havok_class_descriptors.cpp registers it.
// @retail 0x31c4b0
void __cdecl havok_construct_constraint_aggregate(void *storage)
{
	new (storage) s_havok_constraint_aggregate;
}
