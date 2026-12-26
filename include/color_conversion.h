/* Converting between RGB, hue and packed pixels, looking up planar fog and blending fog sheets. */

#ifndef COLOR_CONVERSION_H
#define COLOR_CONVERSION_H

#include "base_definitions.h"

struct s_weighted_accumulator;
struct hsv3f;
struct color3f;
struct color4f;

/* Clamps the weight to [0, 1], adds it to the total weight and adds both RGB colors, amounts and
   distances to the weighted sums. The remainder starts at 1 and is multiplied by one minus each weight. */
void __fastcall fog_accumulate_layer_settings(
	const real *sheet_color, const real *secondary_sheet_color, real minimum_amount, real maximum_amount,
	real start_distance, real end_distance, real blend_weight, s_weighted_accumulator *accumulator);

/* Returns a pointer to the scenario's s_planar_fog_entry, or NULL if there is no scenario
   or the index is out of range. */
byte *__fastcall scenario_get_planar_fog_entry(long index);

/* Writes and returns hsv for RGB channels in [0, 1]. Hue runs from red (0) through green (1/3)
   and blue (2/3) back to red. Gray has zero hue and saturation. */
hsv3f *__fastcall red_green_blue_to_hue(const color3f *rgb, hsv3f *hsv);

/* Writes and returns rgb. Hue must be in [0, 1) unless saturation is zero. */
color3f *__fastcall hue_to_red_green_blue(const hsv3f *hsv, color3f *rgb);

/* Writes and returns channels in [0, 1]. The bytes from high to low are alpha, red, green and blue. */
color4f *__fastcall unpack_color4f(dword pixel, color4f *color);

/* Writes and returns the same RGB channels, ignoring the high byte. */
color3f *__fastcall unpack_color3f(dword pixel, color3f *color);

#endif
