/* The light samples baked for a structure, and the one current sample that animated lighting makes from them.
   A sample describes the light coming from different directions. Nine numbers per color, called
   spherical harmonic coefficients, describe how the light varies with direction.
   With a positive sample cycle length, light_samples_update copies one sample or blends two adjacent samples
   into g_animated_light_sample. The whole structure then shares that light.
   Its channels follow the sample layout so light_samples_evaluate_at_point can copy them out. */

#ifndef ANIMATED_LIGHT_SAMPLE_H
#define ANIMATED_LIGHT_SAMPLE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

enum { k_light_sample_coefficient_count = 9 };

/* The light at a position as nine coefficients per color, and the axis and angle that it turns by in
   each frame. s_level_lightmap in lightmap_object_lookup.h keeps the list of them. */
struct s_structure_light_sample
{
	point3f position;
	real red[k_light_sample_coefficient_count];
	real green[k_light_sample_coefficient_count];
	real blue[k_light_sample_coefficient_count];
	byte unknown78[0x1c];
	vector3f axis;
	real angle;
	vector3f direction; /* light direction, blended like the coefficients. Animated lighting does not use it. */
	byte unknownb0[0x2c];
};

CHECK_SIZE(s_structure_light_sample, 0xdc);
CHECK_OFFSET(s_structure_light_sample, axis, 0x94);
CHECK_OFFSET(s_structure_light_sample, angle, 0xa0);
CHECK_OFFSET(s_structure_light_sample, direction, 0xa4);

/* All baked samples of a structure, as s_level_lightmap keeps them. */
struct s_light_sample_list
{
	long count;
	s_structure_light_sample *entries;
};

CHECK_OFFSET(s_light_sample_list, entries, 4);

/* The renderer keeps one animated lighting sample for the current structure, one array per color. */
struct s_animated_light_sample
{
	real red[k_light_sample_coefficient_count];
	real green[k_light_sample_coefficient_count];
	real blue[k_light_sample_coefficient_count];
};

CHECK_OFFSET(s_animated_light_sample, green, 0x24);
CHECK_OFFSET(s_animated_light_sample, blue, 0x48);
CHECK_SIZE(s_animated_light_sample, 0x6c);

extern s_animated_light_sample g_animated_light_sample;

#endif
