// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating a capsule on the heap from its description. It is one of the
// callbacks in g_havok_capsule_callback_table.
#include "havok_allocated_capsule.h"
#include "havok_capsule_type_create.h"

// Creates and returns a capsule on the heap from the description.
// The new capsule starts with one reference, which belongs to the caller.
// @retail 0x2df320
c_havok_allocated_capsule *__cdecl havok_capsule_type_create(s_havok_rounded_primitive_settings const &description)
{
	return new c_havok_allocated_capsule(description);
}
