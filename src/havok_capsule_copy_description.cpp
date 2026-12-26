// @flags /O2 /GL-
// Havok copies a capsule's settings into a description that can be used to build another capsule.
#include "havok_capsule_description.h"

// Copies the user value, the radius and both end points. The fourth term of each end point goes along.
// @retail 0x2ddcd0
void c_havok_capsule_description_view::havok_capsule_get_description(s_havok_capsule_values *out) const
{
	havok_shape_export_common_fields(out);
	out->endpoint_a = endpoint_a;
	out->endpoint_b = endpoint_b;
}
