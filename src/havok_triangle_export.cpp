// @flags /O2 /GL-

#include "havok_triangle_export.h"

// Exports a triangle's user value, radius and three vertices so another triangle can be built from them.
// @retail 0x2fca60
void __cdecl havok_triangle_type_get_description(c_havok_triangle_description_source const *object, s_havok_triangle_description *out)
{
	object->havok_triangle_export_description(out);
}
