// @flags /O2 /GL-
// Copying the description of a capsule out. It is one of the callbacks in g_physlib_capsule_callback_table.

#include "physlib_capsule_description.h"
#include "physlib_capsule_type_get_description.h"

// Copies the user value, the radius and both end points of a capsule into a description.
// @retail 0x2df2f0
void __cdecl physlib_capsule_type_get_description(c_physlib_capsule_description_view const *capsule, s_physlib_capsule_values *description)
{
	capsule->physlib_capsule_get_description(description);
}
