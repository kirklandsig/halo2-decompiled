// @flags /O2 /GL-
// Copies a swept shape's settings into a description record. The description includes the user
// value and radius from the base shape, the child shape, the speed threshold and the speed reduction.
// s_havok_swept_shape_values is a view of s_havok_sweep_settings. It has the radius and both speeds
// as words, so the export copies them bit for bit.
#include "havok_swept_shape_create.h"

struct s_havok_swept_shape_values : s_havok_shape_export_values
{
	long child;
	long speed_threshold;
	long speed_reduction;
};

// @retail 0x2dbcc0
void c_havok_swept_shape_values_view::havok_swept_shape_get_settings(s_havok_swept_shape_values *out) const
{
	havok_shape_export_common_fields(out);
	out->child = child;
	out->speed_threshold = speed_threshold;
	out->speed_reduction = speed_reduction;
}
