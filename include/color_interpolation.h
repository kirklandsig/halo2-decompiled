/* Blends two colors, channel by channel or by their hue, with or without a tint. */

#ifndef COLOR_INTERPOLATION_H
#define COLOR_INTERPOLATION_H

#include "base_definitions.h"

struct color3f;
struct color4f;

/* Either endpoint can receive the result. Hue blends follow the shorter arc unless the
   long way is requested. */
color3f *__fastcall color_interpolate(color3f *result, color3f const *start_color, color3f const *end_color, dword flags, real fraction);

/* Blends two colors, then applies the tint, which may be null. The blended alpha tells how much of the
   blended color stays. The rest is tint. If both alphas are at most 0.0001, the tint multiplies each
   color channel instead. */
color3f *__fastcall color_interpolate_with_tint(
	color4f const *start_color, color4f const *end_color, dword flags, color3f *result, color3f const *tint, real fraction);

#endif
