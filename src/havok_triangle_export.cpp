// @flags /O2 /GL-

#include "havok_triangle_export.h"

class c_havok_triangle_description_source
{
public:
	void havok_triangle_export_description(s_havok_triangle_description *out) const;
};

// The triangle description includes the user value, radius and all three vertices.
// @retail 0x2fca60
void __cdecl havok_triangle_type_get_description(c_havok_triangle_description_source const *object, s_havok_triangle_description *out)
{
	object->havok_triangle_export_description(out);
}
