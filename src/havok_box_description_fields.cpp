// @flags /O2 /GL-
// Havok (third-party physics library): copies the settings of a box shape out into a description like the one
// it was built from.
#include "havok_box_description.h"

// Copies the user value, radius and half extents of a box into a description. The fourth component of the
// half extents is copied too; in a box it holds the smallest of the three.
// @retail 0x2fe3f0
void c_havok_box_description_source::havok_box_export_description(s_havok_box_description *out) const
{
	havok_shape_export_common_fields(out);
	out->half_extents = half_extents;
}
