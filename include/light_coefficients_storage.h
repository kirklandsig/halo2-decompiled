#ifndef LIGHT_COEFFICIENTS_STORAGE_H
#define LIGHT_COEFFICIENTS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* the current lighting coefficients of the structure: light_samples_update copies or blends them from the light
   samples once a frame and light_samples_evaluate_at_point copies them out. Retail keeps the three color
   channels in one block (0x4b8940-0x4b89ab), in the order every light sample stores them */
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
