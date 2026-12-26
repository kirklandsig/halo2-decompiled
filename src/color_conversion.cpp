// @flags /O2 /Ob1 /arch:SSE /Gr
/* Color conversions (red, green and blue to hue, saturation and value and back, and packed colors to separate
   channels), and two helpers of the fog: the weighted sum of fog sheet settings and the planar fogs of a map. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "color_conversion.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) > (b) ? (b) : (a))

#define k_scenario_planar_fog_entry_size 16
#define k_hue_sector_count 6.0f
#define k_pixel32_alpha_shift 24
#define k_pixel32_red_shift 16
#define k_pixel32_green_shift 8
#define k_pixel32_channel_mask 0xff
#define k_pixel32_channel_max 255.0f

enum
{
	_hue_sector_red_to_yellow = 0,
	_hue_sector_yellow_to_green,
	_hue_sector_green_to_cyan,
	_hue_sector_cyan_to_blue,
	_hue_sector_blue_to_magenta,
	_hue_sector_magenta_to_red
};

/* The weighted sum of fog sheet settings: two colors, minimum and maximum amounts, start and end distances,
   and the sum of the weights, by which the total is divided at the end. remainder is the product of one minus
   each weight. */
struct s_weighted_accumulator
{
	real a[3];
	real b[3];
	real c[4];
	real weight;
	real remainder;
};

// Adds fog sheet settings (two colors, minimum and maximum amounts, start and end distances) to the weighted
// sum with blend_weight clamped to 0 through 1.
// @retail 0x1317a0
void fog_accumulate_layer_settings(const real *sheet_color, const real *secondary_sheet_color, real minimum_amount, real maximum_amount, real start_distance, real end_distance, real blend_weight, s_weighted_accumulator *accumulator)
{
	if (blend_weight < 0.0f)
	{
		blend_weight = 0.0f;
	}
	else if (blend_weight > 1.0f)
	{
		blend_weight = 1.0f;
	}
	accumulator->a[0] += sheet_color[0] * blend_weight;
	accumulator->a[1] += sheet_color[1] * blend_weight;
	accumulator->a[2] += sheet_color[2] * blend_weight;
	accumulator->b[0] += secondary_sheet_color[0] * blend_weight;
	accumulator->b[1] += secondary_sheet_color[1] * blend_weight;
	accumulator->b[2] += secondary_sheet_color[2] * blend_weight;
	accumulator->c[0] += minimum_amount * blend_weight;
	accumulator->c[1] += maximum_amount * blend_weight;
	accumulator->c[2] += start_distance * blend_weight;
	accumulator->c[3] += end_distance * blend_weight;
	accumulator->weight += blend_weight;
	accumulator->remainder *= 1.0f - blend_weight;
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
	s_scenario_planar_fogs_view *scenario = (s_scenario_planar_fogs_view *)g_scenario;
	byte *result = 0;

	if (scenario && index >= 0 && index < scenario->planar_fog_count)
	{
		result = scenario->planar_fogs + index * k_scenario_planar_fog_entry_size;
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
	hsv->hue *= 1.0f / k_hue_sector_count;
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
	real scaled_hue = hsv->hue * k_hue_sector_count;

	if (hsv->saturation == 0.0f)
	{
		rgb->red = rgb->green = rgb->blue = hsv->value;
	}
	else
	{
		long sector = (long)scaled_hue;
		real sector_fraction;
		if ((real)sector > scaled_hue)
		{
			sector--;
		}
		sector_fraction = scaled_hue - (real)sector;
		real minimum_channel = (1.0f - hsv->saturation) * hsv->value;
		real falling_channel = (1.0f - hsv->saturation * sector_fraction) * hsv->value;
		real rising_channel = (1.0f - (1.0f - sector_fraction) * hsv->saturation) * hsv->value;

		switch (sector)
		{
		case _hue_sector_red_to_yellow:
			rgb->red = hsv->value;
			rgb->green = rising_channel;
			rgb->blue = minimum_channel;
			break;
		case _hue_sector_yellow_to_green:
			rgb->red = falling_channel;
			rgb->green = hsv->value;
			rgb->blue = minimum_channel;
			break;
		case _hue_sector_green_to_cyan:
			rgb->red = minimum_channel;
			rgb->green = hsv->value;
			rgb->blue = rising_channel;
			break;
		case _hue_sector_cyan_to_blue:
			rgb->red = minimum_channel;
			rgb->green = falling_channel;
			rgb->blue = hsv->value;
			break;
		case _hue_sector_blue_to_magenta:
			rgb->red = rising_channel;
			rgb->green = minimum_channel;
			rgb->blue = hsv->value;
			break;
		case _hue_sector_magenta_to_red:
			rgb->red = hsv->value;
			rgb->green = minimum_channel;
			rgb->blue = falling_channel;
			break;
		default:
			__assume(0);
		}
	}
	return rgb;
}

// Unpacks a color of 8 bits per channel (from the highest byte: alpha, red, green, blue) into values from 0
// to 1.
// @retail 0x131b20
color4f *unpack_color4f(dword pixel, color4f *color)
{
	color->alpha = (real)(pixel >> k_pixel32_alpha_shift) / k_pixel32_channel_max;
	color->red = (real)((pixel >> k_pixel32_red_shift) & k_pixel32_channel_mask) / k_pixel32_channel_max;
	color->green = (real)((pixel >> k_pixel32_green_shift) & k_pixel32_channel_mask) / k_pixel32_channel_max;
	color->blue = (real)(pixel & k_pixel32_channel_mask) / k_pixel32_channel_max;
	return color;
}

// The same without the alpha: the highest byte is ignored.
// @retail 0x131bb0
color3f *unpack_color3f(dword pixel, color3f *color)
{
	color->red = (real)((pixel >> k_pixel32_red_shift) & k_pixel32_channel_mask) / k_pixel32_channel_max;
	color->green = (real)((pixel >> k_pixel32_green_shift) & k_pixel32_channel_mask) / k_pixel32_channel_max;
	color->blue = (real)(pixel & k_pixel32_channel_mask) / k_pixel32_channel_max;
	return color;
}
