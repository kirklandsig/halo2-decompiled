// @flags /O2 /GL-
// The physics library copies a capsule's settings into a description that can be used to build another capsule.
#include "physlib_capsule_description.h"

// Copies the user value, the radius and both end points. The fourth term of each end point goes along.
// @retail 0x2ddcd0
void c_physlib_capsule_description_view::physlib_capsule_get_description(s_physlib_capsule_values *out) const
{
	physlib_shape_export_common_fields(out);
	out->endpoint_a = endpoint_a;
	out->endpoint_b = endpoint_b;
}
