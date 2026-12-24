// @flags /O2 /Ob1 /arch:SSE /Gr
/* Converts the frequencies and gains of the sound filters to the coefficients that the sound device takes. */

#include "base_definitions.h"
#include <xtl.h>
#include <math.h>
#include "real_math_types.h"
#include "sound_mixbins.h"

// Converts a cutoff frequency in hertz, for output at 48000 samples per second, to the logarithm of the
// filter's coefficient: 4096 steps for a factor of 2, as a negative 16 bit number. Above 8000 Hz the result
// is 0, and below 30 Hz it is the lowest value, 0x8000.
// @retail 0x21e270
long sound_filter_frequency_coefficient(real frequency)
{
	if (frequency < 30.0f)
	{
		return 0x8000;
	}
	if (frequency > 8000.0f)
	{
		return 0;
	}

	real cycles_per_sample = frequency / 48000.0f;
	return real_truncate(logf(2.0f * sinf(cycles_per_sample * 3.14159265f)) * 5909.2788f) & 0xffff;
}

// Converts a gain in decibels to the factor that lowers a level by as much, in steps of 1/32768. Gains above
// 22.5 count as 22.5, and the factor is at most 0xffff, just below 2.
// @retail 0x21e2d0
dword sound_filter_gain_coefficient(real decibels)
{
	if (decibels > 22.5f)
	{
		decibels = 22.5f;
	}

	dword coefficient = (dword)(expf(decibels * -0.115129255f) * 32768.0f);
	if (coefficient > 0xffff)
	{
		coefficient = 0xffff;
	}
	return coefficient;
}
