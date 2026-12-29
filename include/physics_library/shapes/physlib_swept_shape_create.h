/* The swept shape type can build a wrapper from settings and copy those settings back out.
   The settings are the record s_physlib_sweep_settings in physlib_shape_descriptions.h. Two views of it are used here.
   s_physlib_swept_shape_description has the child as a pointer. s_physlib_swept_shape_values has the speeds as
   words. */

#ifndef PHYSLIB_SWEPT_SHAPE_CREATE_H
#define PHYSLIB_SWEPT_SHAPE_CREATE_H

#include "physlib_shape_export.h"
#include "layout_checks.h"

class c_physlib_swept_shape;
struct s_physlib_swept_shape_description;
struct s_physlib_swept_shape_values;

/* This view of c_physlib_swept_shape copies the speeds as words to match the original's code. */
class c_physlib_swept_shape_values_view : public c_physlib_shape_export_view
{
public:
	char sweep_offset_and_threshold_squared[0x14];
	long speed_threshold;
	long speed_reduction;
	char reduced_speed_threshold_squared[4];
	long child;

	void physlib_swept_shape_get_settings(s_physlib_swept_shape_values *out) const;
};

CHECK_OFFSET(c_physlib_swept_shape_values_view, speed_threshold, 0x24);
CHECK_OFFSET(c_physlib_swept_shape_values_view, speed_reduction, 0x28);
CHECK_OFFSET(c_physlib_swept_shape_values_view, child, 0x30);
CHECK_SIZE(c_physlib_swept_shape_values_view, 0x34);

/* Returns a new wrapper that retains info.child and uses the child's radius.
   info.child must not be null. The wrapper starts without an owner or displacement. */
c_physlib_swept_shape *__cdecl physlib_swept_shape_create_from_settings(
	s_physlib_swept_shape_description const &info);

/* Copies the user value, radius, child address and both speed settings to out.
   Copying the child address takes no additional reference. */
void __cdecl physlib_swept_shape_export_settings(
	c_physlib_swept_shape_values_view const *object, s_physlib_swept_shape_values *out);

#endif
