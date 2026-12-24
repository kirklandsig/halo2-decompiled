// @flags /O2 /arch:SSE /Gr
/* Blends two colors, channel by channel or by their hue, with or without a tint. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

hsv3f *red_green_blue_to_hue(const color3f *rgb, hsv3f *hsv);
color3f *hue_to_red_green_blue(const hsv3f *hsv, color3f *rgb);

/* the flags of a blend: blend hue, saturation and value; go the long way round the circle of hues */
enum
{
	_color_interpolation_hsv_bit = 0,
	_color_interpolation_long_way_bit
};

// Blends from the color a (t = 0) to the color b (t = 1). By hue, the blend goes the short way round the
// circle of hues, or the long way if that flag is set too. result may be a or b.
// @retail 0x131c20
color3f *color_interpolate(color3f *result, color3f const *a, color3f const *b, dword flags, real t)
{
	real one_minus_t = 1.0f - t;

	if (flags & (1 << _color_interpolation_hsv_bit))
	{
		hsv3f hsv_a;
		hsv3f hsv_b;
		hsv3f hsv;

		red_green_blue_to_hue(a, &hsv_a);
		red_green_blue_to_hue(b, &hsv_b);
		if ((fabs(hsv_a.hue - hsv_b.hue) > 0.5f) != ((flags >> _color_interpolation_long_way_bit) & 1))
		{
			if (hsv_b.hue > hsv_a.hue)
			{
				hsv_a.hue += 1.0f;
			}
			else
			{
				hsv_b.hue += 1.0f;
			}
		}
		hsv.hue = hsv_a.hue * one_minus_t + hsv_b.hue * t;
		/* Exactly 1 stays unchanged, though hue_to_red_green_blue has no sector for it at nonzero saturation. */
		if (hsv.hue > 1.0f)
		{
			hsv.hue -= 1.0f;
		}
		hsv.saturation = hsv_a.saturation * one_minus_t + hsv_b.saturation * t;
		hsv.value = hsv_a.value * one_minus_t + hsv_b.value * t;
		hue_to_red_green_blue(&hsv, result);
	}
	else
	{
		result->red = a->red * one_minus_t + b->red * t;
		result->green = a->green * one_minus_t + b->green * t;
		result->blue = a->blue * one_minus_t + b->blue * t;
	}

	return result;
}

/* Written this way to match the original's code. */
__declspec(noinline) color3f *color_interpolate_with_tint(color4f const *a, color4f const *b, dword flags, color3f *result, color3f const *tint, real t);

// Blends two colors, then applies the tint, which may be null. The blended alpha tells how much of the
// blended color stays. The rest is tint. If both alphas are at most 0.0001, the tint multiplies each
// color channel instead.
// @retail 0x131d60
color3f *color_interpolate_with_tint(color4f const *a, color4f const *b, dword flags, color3f *result, color3f const *tint, real t)
{
	color_interpolate(result, (color3f const *)&a->red, (color3f const *)&b->red, flags, t);
	if (tint)
	{
		if (a->alpha > 0.0001f || b->alpha > 0.0001f)
		{
			real alpha = (1.0f - t) * a->alpha + b->alpha * t;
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
