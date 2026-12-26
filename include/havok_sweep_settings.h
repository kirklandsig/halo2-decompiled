/* The five words used to create or update a swept shape. */

#ifndef HAVOK_SWEEP_SETTINGS_H
#define HAVOK_SWEEP_SETTINGS_H

#include "layout_checks.h"

#define k_havok_default_sweep_speed_threshold 20.0f
#define k_havok_default_sweep_speed_reduction 5.0f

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

/* The settings constructor stores the child address as a word. The factory reads that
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

#endif
