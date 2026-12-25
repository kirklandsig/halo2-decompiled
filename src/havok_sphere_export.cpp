// @flags /O2 /GL- /GX

#include "havok_sphere_export.h"

class c_havok_sphere_source_view
{
public:
	void havok_sphere_get_description(s_havok_rounded_shape_values *out) const;
};

// Copies the user value and the radius of a sphere into a description.
// @retail 0x2df3e0
void __cdecl havok_sphere_type_get_description(c_havok_sphere_source_view const *object, s_havok_rounded_shape_values *out)
{
	object->havok_sphere_get_description(out);
}
