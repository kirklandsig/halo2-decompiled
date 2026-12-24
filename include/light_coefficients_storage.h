/* Animated lighting uses the same spherical harmonic coefficients throughout the structure.
   Each frame, light_samples_update copies one sample or blends two adjacent samples.
   The channels follow the sample layout so light_samples_evaluate_at_point can copy them out. */

#ifndef LIGHT_COEFFICIENTS_STORAGE_H
#define LIGHT_COEFFICIENTS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_light_coefficients_storage
{
	real red[9];
	real green[9];
	real blue[9];
};

extern s_light_coefficients_storage g_light_coefficients_storage;
typedef char assert_light_coefficients_offset_24[(offsetof(s_light_coefficients_storage, green) == 0x24) ? 1 : -1];
typedef char assert_light_coefficients_offset_48[(offsetof(s_light_coefficients_storage, blue) == 0x48) ? 1 : -1];

typedef char assert_light_coefficients_size[(sizeof(s_light_coefficients_storage) == 0x6c) ? 1 : -1];

#endif
