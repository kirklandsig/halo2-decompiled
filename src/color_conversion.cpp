// @flags /O2 /Ob1 /arch:SSE /Gr
/* Color conversions (red, green and blue to hue, saturation and value and back, and packed colors to separate
   channels), and two helpers of the fog: the weighted sum of layer settings and the planar fogs of a map. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "color_conversion.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) > (b) ? (b) : (a))

/* The weighted sum of fog layer settings: two colors, four values and the sum of the weights, by which the
   total is divided at the end. remainder is the product of one minus each weight. */
struct s_weighted_accumulator
{
	real a[3];
	real b[3];
	real c[4];
	real weight;
	real remainder;
};

// Adds the settings of a fog layer (the colors a and b and the values c0 to c3) to the sum with the weight t,
// which is kept between 0 and 1.
// @retail 0x1317a0
void fog_accumulate_layer_settings(const real *a, const real *b, real c0, real c1, real c2, real c3, real t, s_weighted_accumulator *acc)
{
	if (t < 0.0f)
	{
		t = 0.0f;
	}
	else if (t > 1.0f)
	{
		t = 1.0f;
	}
	acc->a[0] += a[0] * t;
	acc->a[1] += a[1] * t;
	acc->a[2] += a[2] * t;
	acc->b[0] += b[0] * t;
	acc->b[1] += b[1] * t;
	acc->b[2] += b[2] * t;
	acc->c[0] += c0 * t;
	acc->c[1] += c1 * t;
	acc->c[2] += c2 * t;
	acc->c[3] += c3 * t;
	acc->weight += t;
	acc->remainder *= 1.0f - t;
}

/* the part of the scenario that holds its planar fogs, 16 bytes each */
struct s_scenario_planar_fogs_view
{
	byte unknown00[0x348];
	long planar_fog_count;
	byte *planar_fogs;
};

// Returns a planar fog of the scenario by its index, or null if there is none or no scenario is loaded. The
// tag index of the fog is at +8 of the entry.
// @retail 0x1318a0
byte *scenario_get_planar_fog_entry(long index)
{
	s_scenario_planar_fogs_view *globals = (s_scenario_planar_fogs_view *)g_scenario;
	byte *result = 0;

	if (globals && index >= 0 && index < globals->planar_fog_count)
	{
		result = globals->planar_fogs + index * 16;
	}
	return result;
}

// Converts a color from red, green and blue to hue, saturation and value, each from 0 to 1. The hue goes from
// red (0) over green (1/3) and blue (2/3) back to red; it is 0 for a gray.
// @retail 0x1318d0
hsv3f *red_green_blue_to_hue(const color3f *rgb, hsv3f *hsv)
{
	real max_value = MAX(rgb->red, MAX(rgb->green, rgb->blue));
	real min_value = MIN(rgb->red, MIN(rgb->green, rgb->blue));
	real delta = max_value - min_value;
	real saturation;

	hsv->value = max_value;
	if (max_value == 0.0f)
	{
		saturation = 0.0f;
	}
	else
	{
		saturation = delta / max_value;
	}
	hsv->saturation = saturation;
	if (saturation == 0.0f)
	{
		hsv->hue = 0.0f;
		return hsv;
	}

	if (rgb->red == max_value)
	{
		hsv->hue = (rgb->green - rgb->blue) / delta;
	}
	else if (rgb->green == max_value)
	{
		hsv->hue = (rgb->blue - rgb->red) / delta + 2.0f;
	}
	else
	{
		hsv->hue = (rgb->red - rgb->green) / delta + 4.0f;
	}
	hsv->hue *= 1.0f / 6.0f;
	if (hsv->hue < 0.0f)
	{
		hsv->hue += 1.0f;
	}
	return hsv;
}

// Converts a color from hue, saturation and value to red, green and blue. The hue must be at least 0 and less
// than 1: the switch has no case for anything else, unless the color is a gray.
// @retail 0x131a00
color3f *hue_to_red_green_blue(const hsv3f *hsv, color3f *rgb)
{
	real h = hsv->hue * 6.0f;

	if (hsv->saturation == 0.0f)
	{
		rgb->red = rgb->green = rgb->blue = hsv->value;
	}
	else
	{
		long sector = (long)h;
		real f;
		if ((real)sector > h)
		{
			sector--;
		}
		f = h - (real)sector;
		real p = (1.0f - hsv->saturation) * hsv->value;
		real q = (1.0f - hsv->saturation * f) * hsv->value;
		real t = (1.0f - (1.0f - f) * hsv->saturation) * hsv->value;

		switch (sector)
		{
		case 0: rgb->red = hsv->value; rgb->green = t; rgb->blue = p; break;
		case 1: rgb->red = q; rgb->green = hsv->value; rgb->blue = p; break;
		case 2: rgb->red = p; rgb->green = hsv->value; rgb->blue = t; break;
		case 3: rgb->red = p; rgb->green = q; rgb->blue = hsv->value; break;
		case 4: rgb->red = t; rgb->green = p; rgb->blue = hsv->value; break;
		case 5: rgb->red = hsv->value; rgb->green = p; rgb->blue = q; break;
		default: __assume(0);
		}
	}
	return rgb;
}

// Unpacks a color of 8 bits per channel (from the highest byte: alpha, red, green, blue) into values from 0
// to 1.
// @retail 0x131b20
color4f *unpack_color4f(dword pixel, color4f *color)
{
	color->alpha = (real)(pixel >> 24) / 255.0f;
	color->red = (real)((pixel >> 16) & 0xff) / 255.0f;
	color->green = (real)((pixel >> 8) & 0xff) / 255.0f;
	color->blue = (real)(pixel & 0xff) / 255.0f;
	return color;
}

// The same without the alpha: the highest byte is ignored.
// @retail 0x131bb0
color3f *unpack_color3f(dword pixel, color3f *color)
{
	color->red = (real)((pixel >> 16) & 0xff) / 255.0f;
	color->green = (real)((pixel >> 8) & 0xff) / 255.0f;
	color->blue = (real)(pixel & 0xff) / 255.0f;
	return color;
}
