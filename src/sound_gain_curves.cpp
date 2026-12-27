// @flags /O2 /Ob1 /arch:SSE /Gr
/* Converts between linear gain and decibels and blends gains along a curve. The conversions limit
   levels to -64 (silence) through 0 dB. Functions returning decibels return the bits of a real. */

#include "base_definitions.h"
#include <math.h>
#include "sound_mixbins.h"
#include "sound_gain_curves.h"

#define k_decibels_per_decade 20.0f
#define k_decades_per_decibel 0.05f
#define k_natural_log_of_ten 2.3025851f

/* Clamps a real level to the range from -64 to 0 dB and returns the bits of the result. */
static inline long decibels_pin_bits(real decibels)
{
	if (decibels < k_sound_silence_db)
		return k_sound_silence_bits;
	else if (decibels > 0.0f)
		return 0;
	else
		return *(long *)&decibels;
}

/* Clamps a level to the range from -64 to 0 dB. Both the input and the result are the bits of a real. */
static inline long decibels_pin(long decibels)
{
	long result;

	if (*(real *)&decibels < k_sound_silence_db)
		result = k_sound_silence_bits;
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

#if GAME_BUILD
	/* The original rounds neither product. */
	double scaled = (double)*(real *)&pinned * k_decades_per_decibel;
#else
	real scaled = *(real *)&pinned * k_decades_per_decibel;
#endif

	return (real)exp(scaled * k_natural_log_of_ten);
}

// Converts linear gain to decibels and limits the result to the range from -64 to 0.
// @retail 0x2197f0
long sound_gain_to_decibels(real gain)
{
	real value = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
	real decibels;

	if (gain > 0.0f && (value = (real)(k_decibels_per_decade * log10(value)),
		!(value < k_sound_silence_db)))
	{
		decibels = value > 0.0f ? 0.0f : value;
	}
	else
	{
		decibels = k_sound_silence_db;
	}

	return decibels_pin_bits(decibels);
}

// The lower bound is on the left of the first comparison to match the original's code.
#define PIN(value, lower, upper) ((lower) > (value) ? (lower) : ((value) > (upper) ? (upper) : (value)))

// Blends from the start level to the end level as progress goes from 0 to 1. Returns the bits of the level in dB.
// Only the decibel curve blends them directly, without clamping. The other curves blend linear gains.
// An unrecognized curve returns the end level.
// @retail 0x219650
long sound_interpolate_gain(long curve, real start_db, real end_db, real progress)
{
	long result = *(long *)&end_db;

	switch (curve)
	{
	case _sound_gain_curve_decibels:
	{
		real decibels = (end_db - start_db) * progress + start_db;

		result = *(long *)&decibels;
		break;
	}
	case _sound_gain_curve_square_root:
	{
		real start_gain = sound_decibels_to_gain(start_db);
		real end_gain = sound_decibels_to_gain(end_db);
		real fraction;

		// A fade-out reverses the curve so the gain changes fastest at the quieter end.
		if (end_gain > start_gain)
			fraction = (real)sqrt(progress);
		else
			fraction = 1.0f - (real)sqrt(1.0f - progress);
		result = sound_gain_to_decibels((end_gain - start_gain) * fraction + start_gain);
		break;
	}
	case _sound_gain_curve_linear:
	{
		real start_gain = sound_decibels_to_gain(start_db);
		real end_gain = sound_decibels_to_gain(end_db);

		result = sound_gain_to_decibels((end_gain - start_gain) * progress + start_gain);
		break;
	}
	case _sound_gain_curve_smooth_step:
	{
		real start_gain = sound_decibels_to_gain(start_db);
		real end_gain = sound_decibels_to_gain(end_db);
		real fraction = progress * progress * 3.0f - progress * progress * progress * 2.0f;

		fraction = PIN(fraction, 0.0f, 1.0f);
		result = sound_gain_to_decibels((end_gain - start_gain) * fraction + start_gain);
		break;
	}
	}
	return result;
}

/* Blends from silence to a gain in decibels along a curve, as scale goes from 0 to 1. */
// @retail 0x2197b0
long __stdcall sound_gain_from_silence(long curve, real target_db, real scale)
{
	scale = PIN(scale, 0.0f, 1.0f);
	return sound_interpolate_gain(curve, g_sound_silence_db.value, target_db, scale);
}
