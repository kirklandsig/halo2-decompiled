/* Blends two colors, channel by channel or by their hue, with or without a tint. */

#ifndef COLOR_INTERPOLATION_H
#define COLOR_INTERPOLATION_H

#include "base_definitions.h"

struct color3f;
struct color4f;

/* Blends from the color a (t = 0) to the color b (t = 1). By hue, the blend goes the short way round the
   circle of hues, or the long way if that flag is set too. result may be a or b. */
color3f *__fastcall color_interpolate(color3f *result, color3f const *a, color3f const *b, dword flags, real t);

/* Blends two colors, then applies the tint, which may be null. The blended alpha tells how much of the
   blended color stays. The rest is tint. If both alphas are at most 0.0001, the tint multiplies each
   color channel instead. */
color3f *__fastcall color_interpolate_with_tint(
	color4f const *a, color4f const *b, dword flags, color3f *result, color3f const *tint, real t);

#endif
