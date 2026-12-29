// @flags /O2 /Ob1 /arch:SSE /Gr
/* Converts the frequencies and gains of the sound filters to the coefficients that the sound device takes. */

#include "base_definitions.h"
#include <math.h>
#include "real_math_types.h"
#include "sound_mixbins.h"

enum
{
	k_filter_minimum_frequency_coefficient = 0x8000,
	k_filter_coefficient_mask = 0xffff,
	k_filter_maximum_gain_coefficient = 0xffff
};

#define k_filter_minimum_hz 30.0f
#define k_filter_maximum_hz 8000.0f
#define k_device_sample_rate_hz 48000.0f
#define k_pi 3.1415927f
#define k_filter_steps_per_natural_log_unit 5909.279f	/* 4096 / log(2), for 4096 steps per doubling of the sine */
#define k_filter_maximum_gain_db 22.5f
#define k_filter_attenuation_exponent_per_db -0.115129255f	/* -log(10) / 20, so 20 dB divides the level by ten */
#define k_filter_unity_coefficient 32768.0f

// Converts a cutoff frequency in hertz to the sound device's logarithmic filter coefficient.
// Below the supported range it returns the most negative 16-bit code. Above it, it returns zero.
// @retail 0x21e270
long sound_filter_frequency_coefficient(real frequency)
{
	if (frequency < k_filter_minimum_hz)
	{
		return k_filter_minimum_frequency_coefficient;
	}
	if (frequency > k_filter_maximum_hz)
	{
		return 0;
	}

	real cycles_per_sample = frequency / k_device_sample_rate_hz;
	return real_truncate(logf(2.0f * sinf(cycles_per_sample * k_pi)) *
		k_filter_steps_per_natural_log_unit) & k_filter_coefficient_mask;
}

// Converts a gain in decibels to the sound device's filter gain coefficient. A positive gain reduces
// the level. The unsigned coefficient can represent factors just below two.
// @retail 0x21e2d0
dword sound_filter_gain_coefficient(real decibels)
{
	if (decibels > k_filter_maximum_gain_db)
	{
		decibels = k_filter_maximum_gain_db;
	}

	dword coefficient = (dword)(expf(decibels * k_filter_attenuation_exponent_per_db) * k_filter_unity_coefficient);
	if (coefficient > k_filter_maximum_gain_coefficient)
	{
		coefficient = k_filter_maximum_gain_coefficient;
	}
	return coefficient;
}
