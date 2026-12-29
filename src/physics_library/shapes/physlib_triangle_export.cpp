// @flags /O2 /GL-

#include "physlib_triangle_export.h"

// Exports a triangle's user value, radius and three vertices so another triangle can be built from them.
// @retail 0x2fca60
void __cdecl physlib_triangle_type_get_description(c_physlib_triangle_description_source const *object, s_physlib_triangle_description *out)
{
	object->physlib_triangle_export_description(out);
}
