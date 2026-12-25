// @flags /O2 /Ob1 /arch:SSE /Gr
/* Converts between linear gain and decibels and blends gains along a curve. The conversions limit
   levels to -64 (silence) through 0 dB. Curve 0 interpolates the supplied decibels without clamping.
   Functions returning decibels return the bits of a real. */

#include "base_definitions.h"
#include <math.h>
#include "sound_mixbins.h"
#include "sound_gain_curves.h"

/* limits decibels to -64 to 0 */
static inline long decibels_pin_bits(real decibels)
{
	if (decibels < -64.0f)
		return 0xc2800000;
	else if (decibels > 0.0f)
		return 0;
	else
		return *(long *)&decibels;
}

/* the same for decibels that are held as the bits of a real */
static inline long decibels_pin(long decibels)
{
	long result;

	if (*(real *)&decibels < -64.0f)
		result = 0xc2800000;
	else if (*(real *)&decibels > 0.0f)
		result = 0;
	else
		result = decibels;
	return result;
}

/* Converts decibels, limited to -64 to 0, to a linear gain from about 0.0006 to 1. */
// @retail 0x2195f0
real sound_decibels_to_gain(real decibels)
{
	long pinned = decibels_pin(*(long *)&decibels);

	real scaled = *(real *)&pinned * 0.05f;

	return (real)exp(scaled * 2.3025851f);
}

// Converts linear gain to decibels and limits the result to the range from -64 to 0.
// @retail 0x2197f0
long sound_gain_to_decibels(real gain)
{
	real value = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
	real decibels;

	if (gain > 0.0f && (value = (real)(20.0f * log10(value)), !(value < -64.0f)))
	{
		decibels = value > 0.0f ? 0.0f : value;
	}
	else
	{
		decibels = -64.0f;
	}

	return decibels_pin_bits(decibels);
}

#define PIN(value, lower, upper) ((lower) > (value) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* Blends from lower to upper, both in decibels, as t goes from 0 to 1. curve: 0 even in decibels, 1 even in
   linear gain, 2 along a square root, which changes fast at the quieter end, 3 a smooth step in linear gain.
   Any other curve gives upper. */
// @retail 0x219650
long sound_interpolate_gain(long curve, real lower, real upper, real t)
{
	long result = *(long *)&upper;

	switch (curve)
	{
	case 0:
	{
		real decibels = (upper - lower) * t + lower;

		result = *(long *)&decibels;
		break;
	}
	case 2:
	{
		real lower_gain = sound_decibels_to_gain(lower);
		real upper_gain = sound_decibels_to_gain(upper);
		real fraction;

		if (upper_gain > lower_gain)
			fraction = (real)sqrt(t);
		else
			fraction = 1.0f - (real)sqrt(1.0f - t);
		result = sound_gain_to_decibels((upper_gain - lower_gain) * fraction + lower_gain);
		break;
	}
	case 1:
	{
		real lower_gain = sound_decibels_to_gain(lower);
		real upper_gain = sound_decibels_to_gain(upper);

		result = sound_gain_to_decibels((upper_gain - lower_gain) * t + lower_gain);
		break;
	}
	case 3:
	{
		real lower_gain = sound_decibels_to_gain(lower);
		real upper_gain = sound_decibels_to_gain(upper);
		real fraction = t * t * 3.0f - t * t * t * 2.0f;

		fraction = PIN(fraction, 0.0f, 1.0f);
		result = sound_gain_to_decibels((upper_gain - lower_gain) * fraction + lower_gain);
		break;
	}
	}
	return result;
}

/* Blends from silence to a gain in decibels along a curve, as scale goes from 0 to 1. */
// @retail 0x2197b0
long __stdcall sound_gain_from_silence(long curve, real gain, real scale)
{
	scale = PIN(scale, 0.0f, 1.0f);
	return sound_interpolate_gain(curve, g_sound_silence_db.value, gain, scale);
}
