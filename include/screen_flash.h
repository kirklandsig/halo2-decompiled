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
   g_camera_effects_flash_type_table. Types 0 through 6 give the e_screen_flash_blend of the same number
   (frame_storage.h). Type 0 is no flash. The fade follows curve_evaluate_transition, and curve is an
   e_transition_curve (curve_tables.h). amount is the strength before the fade. The strength drawn is
   clamped to 0 through 1. */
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
