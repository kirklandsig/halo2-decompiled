/* What the descriptions of collision shapes have in common, and the settings of a swept shape. A description is
   a record from which the game creates a shape. Its constructor sets the defaults.
   A swept shape follows the motion of its body in collision queries. Its sweep has nothing to do with the
   broad phase sweep in havok_axis_sweep.h. */

#ifndef HAVOK_SHAPE_DESCRIPTIONS_H
#define HAVOK_SHAPE_DESCRIPTIONS_H

#include "havok_referenced_objects.h"
#include "layout_checks.h"

/* World units per second. s_havok_sweep_settings tells what the two speeds do. */
#define k_havok_default_sweep_speed_threshold 20.0f
#define k_havok_default_sweep_speed_reduction 5.0f

/* The start of every shape description. */
struct s_havok_shape_description
{
	long user_value; /* A number for the game's own use (shape_user_value.h), zero at first. */

	s_havok_shape_description();
};

/* The description of a convex shape. It adds no field. */
struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

/* The description of a convex shape with a radius around its points, edges or faces. */
struct s_havok_radius_description : s_havok_convex_description
{
	float radius; /* World units, 0.05 at first. */

	s_havok_radius_description();
};

CHECK_SIZE(s_havok_shape_description, 4);
CHECK_SIZE(s_havok_convex_description, 4);
CHECK_SIZE(s_havok_radius_description, 8);

/* The settings of a swept shape: the child that it wraps and two speeds, in world units per second.
   havok_swept_shape_create.cpp and havok_swept_shape_export.cpp see the same five words through records of their own,
   s_havok_swept_shape_description and s_havok_swept_shape_values. */
struct s_havok_sweep_settings : s_havok_radius_description
{
	long child; /* The child's address, zero at first. The creation of a shape needs it. Nothing else reads it. */
	float speed_threshold; /* The shape is swept only while its body moves faster than this. */
	float speed_reduction; /* A contact can slow the body to speed_threshold minus this. */

	s_havok_sweep_settings();
};

CHECK_SIZE(s_havok_sweep_settings, 0x14);
CHECK_OFFSET(s_havok_sweep_settings, child, 8);

/* The description of c_shape_reference, the base of tree shapes: the user value and the child's address, both zero
   at first. */
struct s_havok_shape_reference_description : s_havok_shape_description
{
	long child;

	s_havok_shape_reference_description();
};

CHECK_SIZE(s_havok_shape_reference_description, 8);

/* An array in the description of a shape list or a sphere set, empty at first. The high bit of capacity_and_flags
   says that the array does not own its memory. */
struct s_havok_empty_shape_array
{
	void *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_empty_shape_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
};

CHECK_SIZE(s_havok_empty_shape_array, 12);

#endif
