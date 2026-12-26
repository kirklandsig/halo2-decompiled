// @flags /O2 /Ob1 /arch:SSE /Gr
/* Color conversions (red, green and blue to hue, saturation and value and back, and packed colors to separate
   channels), and two helpers of the fog: the weighted sum of fog sheet settings and the planar fogs of a map. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "color_conversion.h"
#include "fog_records.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) > (b) ? (b) : (a))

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

// Adds fog sheet settings (two colors, minimum and maximum amounts, start and end distances) to the weighted
// sum with blend_weight clamped to 0 through 1. The caller divides by the accumulated weight.
// remainder starts at 1 and tracks the fraction left uncovered by successive contributions.
// @retail 0x1317a0
void fog_accumulate_layer_settings(const real *sheet_color, const real *secondary_sheet_color, real minimum_amount, real maximum_amount,
	real start_distance, real end_distance, real blend_weight, s_weighted_accumulator *accumulator)
{
	if (blend_weight < 0.0f)
	{
		blend_weight = 0.0f;
	}
	else if (blend_weight > 1.0f)
	{
		blend_weight = 1.0f;
	}
	accumulator->color.red += sheet_color[0] * blend_weight;
	accumulator->color.green += sheet_color[1] * blend_weight;
	accumulator->color.blue += sheet_color[2] * blend_weight;
	accumulator->secondary_color.red += secondary_sheet_color[0] * blend_weight;
	accumulator->secondary_color.green += secondary_sheet_color[1] * blend_weight;
	accumulator->secondary_color.blue += secondary_sheet_color[2] * blend_weight;
	accumulator->minimum_amount += minimum_amount * blend_weight;
	accumulator->maximum_amount += maximum_amount * blend_weight;
	accumulator->start_distance += start_distance * blend_weight;
	accumulator->end_distance += end_distance * blend_weight;
	accumulator->weight += blend_weight;
	accumulator->remainder *= 1.0f - blend_weight;
}

CHECK_OFFSET(s_loaded_scenario, planar_fog_count, 0x348);
CHECK_OFFSET(s_loaded_scenario, planar_fogs, 0x34c);

// Returns the scenario's s_planar_fog_entry or NULL if the index has no entry.
// @retail 0x1318a0
byte *scenario_get_planar_fog_entry(long index)
{
	s_loaded_scenario *scenario = g_scenario;
	byte *result = 0;

	if (scenario && index >= 0 && index < scenario->planar_fog_count)
	{
		result = (byte *)&scenario->planar_fogs[index];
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

	// Work in sixths of a turn. The red sector straddles zero, so its hue can come out negative.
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

	// With no saturation, every hue gives the same gray.
	if (hsv->saturation == 0.0f)
	{
		rgb->red = rgb->green = rgb->blue = hsv->value;
	}
	else
	{
		// Each sixth of the color wheel changes just one channel.
		long sector = (long)scaled_hue;
		real sector_fraction;
		if ((real)sector > scaled_hue)
		{
			sector--;
		}
		sector_fraction = scaled_hue - (real)sector;
		// Saturation sets how far that channel can fall below the brightest.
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
