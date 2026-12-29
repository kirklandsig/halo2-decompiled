// @flags /O2 /GL- /GX
// Creating a capsule on the heap from its description. It is one of the callbacks in g_physlib_capsule_callback_table.
#include "physlib_allocated_capsule.h"
#include "physlib_capsule_type_create.h"

// Creates and returns a capsule on the heap from the description.
// The new capsule starts with one reference, which belongs to the caller.
// @retail 0x2df320
c_physlib_allocated_capsule *__cdecl physlib_capsule_type_create(s_physlib_rounded_primitive_settings const &description)
{
	return new c_physlib_allocated_capsule(description);
}
