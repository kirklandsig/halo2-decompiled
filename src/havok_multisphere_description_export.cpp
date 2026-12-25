// @flags /O2 /GL-
// The export callback copies the shape's user value and appends the sphere centres and radii
// to the description without clearing existing entries.

#include "havok_multisphere_description_export.h"

struct s_havok_multisphere_description;

class c_havok_multisphere_source
{
public:
	void havok_multisphere_export_description(s_havok_multisphere_description *out) const;
};

// @retail 0x2fc530
void __cdecl havok_multisphere_type_get_description(c_havok_multisphere_source const *object, s_havok_multisphere_description *out)
{
	object->havok_multisphere_export_description(out);
}
