// @flags /O2 /GL- /GX
#include "havok_constraint_aggregate.h"
#include <new>
// Nullable placement construction of the existing contact aggregate.
// @retail 0x31c4b0
void __cdecl havok_construct_constraint_aggregate(void *storage)
{
	new (storage) s_havok_constraint_aggregate;
}
