// @flags /O2 /GL-
// Copies a swept shape's settings into a description record. The description includes the user
// value and radius from the base shape, the child shape, the speed threshold and the speed reduction.
// s_physlib_swept_shape_values is a view of s_physlib_sweep_settings. It has the radius and both speeds
// as words, so the export copies them bit for bit.
#include "physlib_swept_shape_create.h"

struct s_physlib_swept_shape_values : s_physlib_shape_export_values
{
	long child;
	long speed_threshold;
	long speed_reduction;
};

// @retail 0x2dbcc0
void c_physlib_swept_shape_values_view::physlib_swept_shape_get_settings(s_physlib_swept_shape_values *out) const
{
	physlib_shape_export_common_fields(out);
	out->child = child;
	out->speed_threshold = speed_threshold;
	out->speed_reduction = speed_reduction;
}
