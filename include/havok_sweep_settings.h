/* Common collision shape descriptions and the settings for a swept shape. */

#ifndef HAVOK_SWEEP_SETTINGS_H
#define HAVOK_SWEEP_SETTINGS_H

#include "havok_referenced_objects.h"
#include "layout_checks.h"

#define k_havok_default_sweep_speed_threshold 20.0f
#define k_havok_default_sweep_speed_reduction 5.0f

/* Every shape description starts with a user value that defaults to zero. */
struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

struct s_havok_radius_description : s_havok_convex_description
{
	float radius;

	s_havok_radius_description();
};

CHECK_SIZE(s_havok_shape_description, 4);
CHECK_SIZE(s_havok_convex_description, 4);
CHECK_SIZE(s_havok_radius_description, 8);

/* The child to wrap and the two speeds of a swept shape, in world units per second. The pair agent sweeps
   the shape only while its body moves faster than speed_threshold. The contact speed limiter can slow the
   body on impact to speed_threshold minus speed_reduction.
   The settings constructor stores the child address as a word. The factory reads that
   word as a pointer in s_havok_swept_shape_description. Export copies the five words
   through s_havok_swept_shape_values, including the bits of both speeds. */
struct s_havok_sweep_settings : s_havok_radius_description
{
	long child;
	float speed_threshold;
	float speed_reduction;

	s_havok_sweep_settings();
};

CHECK_SIZE(s_havok_sweep_settings, 0x14);
CHECK_OFFSET(s_havok_sweep_settings, child, 8);

/* Wrappers and trees start with a user value and a child address. */
struct s_havok_empty_shape_pair : s_havok_shape_description
{
	long child;

	s_havok_empty_shape_pair();
};

CHECK_SIZE(s_havok_empty_shape_pair, 8);

/* Shape lists and sphere sets start with empty arrays. The high bit marks storage the array does not own. */
struct s_havok_empty_shape_array
{
	void *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_empty_shape_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
};

CHECK_SIZE(s_havok_empty_shape_array, 12);

#endif
