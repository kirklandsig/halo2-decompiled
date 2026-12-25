/* Color conversions (red, green and blue to hue, saturation and value and back, and packed colors to
   separate channels), and two helpers of the fog: the weighted sum of layer settings and the planar
   fogs of a map. */

#ifndef COLOR_CONVERSION_H
#define COLOR_CONVERSION_H

#include "base_definitions.h"

struct s_weighted_accumulator;
struct hsv3f;
struct color3f;
struct color4f;

/* Adds the settings of a fog layer (the colors a and b and the values c0 to c3) to the sum with the weight
   t, which is kept between 0 and 1. */
void __fastcall fog_accumulate_layer_settings(
	const real *a, const real *b, real c0, real c1, real c2, real c3, real t, s_weighted_accumulator *acc);

/* Returns a planar fog of the scenario by its index, or null if there is none or no scenario is loaded.
   The tag index of the fog is at +8 of the entry. */
byte *__fastcall scenario_get_planar_fog_entry(long index);

/* Converts a color from red, green and blue to hue, saturation and value, each from 0 to 1. The hue goes
   from red (0) over green (1/3) and blue (2/3) back to red; it is 0 for a gray. */
hsv3f *__fastcall red_green_blue_to_hue(const color3f *rgb, hsv3f *hsv);

/* Converts a color from hue, saturation and value to red, green and blue. The hue must be at least 0 and
   less than 1: the switch has no case for anything else, unless the color is a gray. */
color3f *__fastcall hue_to_red_green_blue(const hsv3f *hsv, color3f *rgb);

/* Unpacks a color of 8 bits per channel (from the highest byte: alpha, red, green, blue) into values from
   0 to 1. */
color4f *__fastcall unpack_color4f(dword pixel, color4f *color);

/* The same without the alpha: the highest byte is ignored. */
color3f *__fastcall unpack_color3f(dword pixel, color3f *color);

#endif
