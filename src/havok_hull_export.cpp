// @flags /O2 /GL-
// Exports a convex hull into a hull description for its type descriptor.

#include "havok_hull_export.h"

// Exports a convex hull description into out.
// The convex hull's type descriptor uses this callback.
// @retail 0x2fd090
void __cdecl havok_hull_type_get_description(c_havok_hull_description_source const *object, s_havok_convex_hull_description *out)
{
	object->havok_hull_export_description(out);
}
