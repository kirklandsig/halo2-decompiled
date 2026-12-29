// @flags /O2 /GL- /GX

#include "physlib_sphere_export.h"

// Copies the user value and the radius of a sphere into a description.
// @retail 0x2df3e0
void __cdecl physlib_sphere_type_get_description(c_physlib_sphere_source_view const *object, s_physlib_shape_export_values *out)
{
	object->physlib_sphere_get_description(out);
}
