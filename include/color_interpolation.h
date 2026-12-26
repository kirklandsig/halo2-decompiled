/* Blends two colors, channel by channel or by their hue, with or without a tint. */

#ifndef COLOR_INTERPOLATION_H
#define COLOR_INTERPOLATION_H

#include "base_definitions.h"

struct color3f;
struct color4f;

/* Blends from start_color at fraction 0 to end_color at 1. Flag bit 0 selects HSV instead of RGB.
   In HSV, bit 1 takes the long arc, a full turn for equal hues. An interpolated hue of exactly 1
   passes unchanged to hue_to_red_green_blue, which has no sector for it at nonzero saturation.
   Returns result, which may be either input. */
color3f *__fastcall color_interpolate(
	color3f *result, color3f const *start_color, color3f const *end_color, dword flags, real fraction);

/* Blends two colors, then applies the tint, which may be null. The blended alpha tells how much of the
   blended color stays. The rest is tint. If both alphas are at most 0.0001, the tint multiplies each
   color channel instead. Returns result. */
color3f *__fastcall color_interpolate_with_tint(
	color4f const *start_color, color4f const *end_color, dword flags, color3f *result,
	color3f const *tint, real fraction);

#endif
