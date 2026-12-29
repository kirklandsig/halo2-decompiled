// @flags /O2 /GL-
// Copies a sphere's user value and radius into its description.
// The sphere type's export callback calls this method, and the common exporter preserves the radius bits.
#include "physlib_sphere_export.h"

// @retail 0x2decc0
void c_physlib_sphere_source_view::physlib_sphere_get_description(s_physlib_shape_export_values *out) const
{
	physlib_shape_export_common_fields(out);
}
