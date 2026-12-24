// @flags /O2 /Ob1 /arch:SSE /Gr
/* SOUND_FILTER_COEFFICIENTS.CPP: DirectSound filter coefficients (the same object as
   sound_mixbins.cpp in retail; /Ob1 keeps them out of line, as retail's
   other callers do) */

#include "base_definitions.h"
#include <xtl.h>
#include <math.h>
#include "real_math_types.h"
#include "sound_mixbins.h"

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

	real local_0 = frequency / 48000.0f;
	return real_truncate(logf(2.0f * sinf(local_0 * 3.14159265f)) * 5909.2788f) & 0xffff;
}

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
