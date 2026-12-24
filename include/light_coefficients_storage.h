#ifndef LIGHT_COEFFICIENTS_STORAGE_H
#define LIGHT_COEFFICIENTS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* the current lighting coefficients of the structure: 0x22850 copies or blends them from the light
   samples once a frame and 0x22cf0 copies them out. Retail keeps the three color channels in one block
   (0x4b8940-0x4b89ab), in the order every light sample stores them */
struct s_light_coefficients_storage
{
	real red[9];
	real green[9];
	real blue[9];
};

extern s_light_coefficients_storage g_light_coefficients_storage;
#define g_4b8940 (g_light_coefficients_storage.red)
#define g_4b8964 (g_light_coefficients_storage.green)
#define g_4b8988 (g_light_coefficients_storage.blue)
typedef char assert_light_coefficients_offset_24[(offsetof(s_light_coefficients_storage, green) == 0x24) ? 1 : -1];
typedef char assert_light_coefficients_offset_48[(offsetof(s_light_coefficients_storage, blue) == 0x48) ? 1 : -1];

typedef char assert_light_coefficients_size[(sizeof(s_light_coefficients_storage) == 0x6c) ? 1 : -1];

#endif
