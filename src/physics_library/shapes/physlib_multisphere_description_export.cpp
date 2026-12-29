// @flags /O2 /GL-
// The export callback copies the shape's user value and appends the sphere centers and radii
// to the description without clearing existing entries.

#include "physlib_multisphere_description_export.h"

// @retail 0x2fc530
void __cdecl physlib_multisphere_type_get_description(c_physlib_multisphere_source const *object, s_physlib_multisphere_description *out)
{
	object->physlib_multisphere_export_description(out);
}
