/* Converting red, green and blue (RGB) to hue, saturation and value (HSV) and back.
   Unpacking pixels into separate channels. See color_packing.h for packing. */

#ifndef COLOR_CONVERSION_H
#define COLOR_CONVERSION_H

#include "base_definitions.h"

struct hsv3f;
struct color3f;
struct color4f;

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
