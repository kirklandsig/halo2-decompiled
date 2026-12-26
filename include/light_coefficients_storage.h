/* Animated lighting uses the same spherical harmonic coefficients throughout the structure.
   With a positive sample cycle length, light_samples_update copies one sample or blends two adjacent samples.
   The channels follow the sample layout so light_samples_evaluate_at_point can copy them out. */

#ifndef LIGHT_COEFFICIENTS_STORAGE_H
#define LIGHT_COEFFICIENTS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

enum { k_light_sample_coefficient_count = 9 };

/* Each sample gives nine coefficients per color and the axis and angle of rotation per frame. */
struct s_structure_light_sample
{
	point3f position;
	real red[k_light_sample_coefficient_count];
	real green[k_light_sample_coefficient_count];
	real blue[k_light_sample_coefficient_count];
	byte unknown78[0x1c];
	vector3f axis;
	real angle;
	vector3f direction;
	byte unknownb0[0x2c];
};

CHECK_SIZE(s_structure_light_sample, 0xdc);
CHECK_OFFSET(s_structure_light_sample, axis, 0x94);
CHECK_OFFSET(s_structure_light_sample, angle, 0xa0);

struct s_light_sample_source
{
	long count;
	s_structure_light_sample *entries;
};

struct s_light_sample_structure
{
	byte unknown00[0x38];
	s_light_sample_source samples;
};

CHECK_OFFSET(s_light_sample_structure, samples, 0x38);
CHECK_OFFSET(s_light_sample_structure, samples.entries, 0x3c);
CHECK_OFFSET(s_structure_light_sample, direction, 0xa4);

/* The renderer keeps one animated lighting sample for the current structure, one array per color. */
struct s_light_coefficients_storage
{
	real red[k_light_sample_coefficient_count];
	real green[k_light_sample_coefficient_count];
	real blue[k_light_sample_coefficient_count];
};

CHECK_OFFSET(s_light_coefficients_storage, green, 0x24);
CHECK_OFFSET(s_light_coefficients_storage, blue, 0x48);
CHECK_SIZE(s_light_coefficients_storage, 0x6c);

extern s_light_coefficients_storage g_light_coefficients_storage;

#endif
