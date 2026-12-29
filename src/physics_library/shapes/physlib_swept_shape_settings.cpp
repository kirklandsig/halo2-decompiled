// @flags /O2 /GL-
// Applying sweep settings updates the user value and speed limits while keeping the child and its radius.

#include "physlib_swept_shape.h"
#include "shape_user_value.h"

// Updates the swept shape's user value, speed threshold and speed reduction.
// Stores the squares of the full and reduced thresholds. The swept pair agent tests the full one against squared speed.
// @retail 0x2dbcf0
void c_physlib_swept_shape::physlib_swept_shape_set_settings(s_physlib_sweep_settings const *settings)
{
	((c_physlib_shape_user_value *)this)->physlib_shape_set_user_value(&settings->user_value);
	speed_threshold = settings->speed_threshold;
	speed_threshold_squared = settings->speed_threshold * settings->speed_threshold;
	float reduction = settings->speed_reduction;
	speed_reduction = reduction;
	float reduced_threshold = speed_threshold - reduction;
	reduced_speed_threshold_squared = reduced_threshold * reduced_threshold;
}
