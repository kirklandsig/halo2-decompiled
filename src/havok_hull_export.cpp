// @flags /O2 /GL-

#include "havok_hull_export.h"

class c_havok_hull_description_source
{
public:
	void havok_hull_export_description(s_havok_convex_hull_description *out) const;
};

// The convex hull's type descriptor uses this callback to export a hull description.
// @retail 0x2fd090
void __cdecl havok_hull_type_get_description(c_havok_hull_description_source const *object, s_havok_convex_hull_description *out)
{
	object->havok_hull_export_description(out);
}
