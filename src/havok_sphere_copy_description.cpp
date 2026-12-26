// @flags /O2 /GL-
// The two words of a sphere description hold the user value and the radius, in that order.
// The common exporter copies the radius bits unchanged.
#include "havok_shape_export.h"

class c_havok_sphere_source_view : public c_havok_shape_export_view
{
public:
	void havok_sphere_get_description(s_havok_shape_export_values *out) const;
};

// @retail 0x2decc0
void c_havok_sphere_source_view::havok_sphere_get_description(s_havok_shape_export_values *out) const
{
	havok_shape_export_common_fields(out);
}
