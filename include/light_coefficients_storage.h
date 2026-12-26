/* Animated lighting uses the same spherical harmonic coefficients throughout the structure.
   With a positive sample cycle length, light_samples_update copies one sample or blends two adjacent samples.
   The channels follow the sample layout so light_samples_evaluate_at_point can copy them out. */

#ifndef LIGHT_COEFFICIENTS_STORAGE_H
#define LIGHT_COEFFICIENTS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

enum { k_light_sample_coefficient_count = 9 };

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
