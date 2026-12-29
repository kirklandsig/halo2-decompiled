// @flags /O2 /GL-
// Exports a convex hull into a hull description for its type descriptor.

#include "physlib_hull_export.h"

// Copies the hull's user value, radius, planes and vertices into out.
// The caller must initialize both arrays in out before the call.
// The convex hull's type descriptor uses this callback.
// @retail 0x2fd090
void __cdecl physlib_hull_type_get_description(c_physlib_hull_description_source const *object, s_physlib_convex_hull_description *out)
{
	object->physlib_hull_export_description(out);
}
