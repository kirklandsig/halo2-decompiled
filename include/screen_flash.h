/* A flash of color over a player's view, as a damage or weapon tag asks for it and as the
   local camera plays it. */

#ifndef SCREEN_FLASH_H
#define SCREEN_FLASH_H

#include "base_definitions.h"
#include "real_math_types.h"

/* A screen flash color stores red, green and blue in the i, j and k components. */
struct s_screen_flash_color
{
	real alpha;
	vector3f rgb;
};

/* A flash sent to a local camera. The type selects how the color blends with the picture, through
   g_camera_effects_flash_type_table. Type 0 is no flash. The fade follows curve_evaluate_transition. */
struct s_screen_flash_request
{
	short type;
	short priority; /* A request is dropped while a flash of higher priority outlasts it. */
	real duration;  /* Seconds on request, ticks in the active flash. */
	short curve;
	byte unknown0a[2];
	real amount;
	s_screen_flash_color color;
};

#endif
