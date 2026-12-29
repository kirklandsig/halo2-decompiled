// @flags /O2 /arch:SSE /Gr
/* Blends two colors, channel by channel or by their hue, with or without a tint. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include "color_conversion.h"

#define k_tint_alpha_threshold 0.0001f
#define k_half_hue_turn 0.5f

enum
{
	_color_interpolation_hsv_bit = 0,
	_color_interpolation_long_way_bit
};

// Blends from start_color (fraction = 0) to end_color (fraction = 1). By hue, the blend goes the short way
// round the circle of hues, or the long way if that flag is set too. result may be start_color or end_color.
// @retail 0x131c20
color3f *color_interpolate(color3f *result, color3f const *start_color, color3f const *end_color, dword flags, real fraction)
{
	real start_weight = 1.0f - fraction;

	if (flags & (1 << _color_interpolation_hsv_bit))
	{
		hsv3f start_hsv;
		hsv3f end_hsv;
		hsv3f blended_hsv;

		red_green_blue_to_hue(start_color, &start_hsv);
		red_green_blue_to_hue(end_color, &end_hsv);

		// Lift the smaller hue by one turn when the chosen arc crosses zero.
		// Equal hues take a full turn if the long way is requested.
		if ((fabs(start_hsv.hue - end_hsv.hue) > k_half_hue_turn) != ((flags >> _color_interpolation_long_way_bit) & 1))
		{
			if (end_hsv.hue > start_hsv.hue)
			{
				start_hsv.hue += 1.0f;
			}
			else
			{
				end_hsv.hue += 1.0f;
			}
		}
		blended_hsv.hue = start_hsv.hue * start_weight + end_hsv.hue * fraction;
		/* Exactly 1 stays unchanged, though hue_to_red_green_blue has no sector for it at nonzero saturation. */
		if (blended_hsv.hue > 1.0f)
		{
			blended_hsv.hue -= 1.0f;
		}
		blended_hsv.saturation = start_hsv.saturation * start_weight + end_hsv.saturation * fraction;
		blended_hsv.value = start_hsv.value * start_weight + end_hsv.value * fraction;
		hue_to_red_green_blue(&blended_hsv, result);
	}
	else
	{
		result->red = start_color->red * start_weight + end_color->red * fraction;
		result->green = start_color->green * start_weight + end_color->green * fraction;
		result->blue = start_color->blue * start_weight + end_color->blue * fraction;
	}

	return result;
}

/* Written this way to match the original's code. */
__declspec(noinline) color3f *color_interpolate_with_tint(
	color4f const *start_color, color4f const *end_color, dword flags, color3f *result, color3f const *tint, real fraction);

// Blends two colors, then applies the tint, which may be null. The blended alpha tells how much of the
// blended color stays. The rest is tint. If both alphas are at most 0.0001, the tint multiplies each
// color channel instead.
// @retail 0x131d60
color3f *color_interpolate_with_tint(
	color4f const *start_color, color4f const *end_color, dword flags, color3f *result, color3f const *tint, real fraction)
{
	color_interpolate(result, &start_color->rgb, &end_color->rgb, flags, fraction);
	if (tint)
	{
		if (start_color->alpha > k_tint_alpha_threshold || end_color->alpha > k_tint_alpha_threshold)
		{
			real alpha = (1.0f - fraction) * start_color->alpha + end_color->alpha * fraction;
			real tint_weight = 1.0f - alpha;
			result->red = tint->red * tint_weight + result->red * alpha;
			result->green = tint->green * tint_weight + result->green * alpha;
			result->blue = tint->blue * tint_weight + result->blue * alpha;
		}
		else
		{
			result->red = result->red * tint->red;
			result->green = tint->green * result->green;
			result->blue = tint->blue * result->blue;
		}
	}
	return result;
}
