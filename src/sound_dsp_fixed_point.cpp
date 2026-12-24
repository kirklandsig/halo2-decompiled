// @flags /O2 /Ob1 /arch:SSE /Gr
/* SOUND_DSP_FIXED_POINT.CPP: a real in [-1, 1] to the DSP's 24 bit fixed point.
   Part of the sound transmission file (src/sound_transmission_and_effects.cpp); retail calls
   it out of line from 0x2222c0, which this file's /Ob1 reproduces. */

#include "base_definitions.h"

#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

const real g_sound_dsp_fixed24_negative_scale = -8388608.0f;
const real g_sound_dsp_fixed24_positive_scale = 8388607.0f;

#if GAME_BUILD
/* a compiler that does not take a result an assembly block leaves on the
   float unit's stack reads other registers and leaves the value there; the
   product of two reals is exact in a double, so these give the same numbers */
PRIVATE __forceinline double sound_dsp_scale_negative_fraction(real arg_0)
{
	return (double)arg_0 * g_sound_dsp_fixed24_negative_scale;
}

PRIVATE __forceinline double sound_dsp_scale_positive_fraction(real arg_0)
{
	return (double)arg_0 * g_sound_dsp_fixed24_positive_scale;
}
#else
PRIVATE __forceinline double sound_dsp_scale_negative_fraction(real arg_0)
{
	__asm
	{
		fld arg_0
		fmul g_sound_dsp_fixed24_negative_scale
	}
}

PRIVATE __forceinline double sound_dsp_scale_positive_fraction(real arg_0)
{
	__asm
	{
		fld arg_0
		fmul g_sound_dsp_fixed24_positive_scale
	}
}
#endif

// Clamps a value between -1 and 1 and encodes it as a signed 24-bit fixed-point fraction.
// @retail 0x2221d0
long sound_dsp_encode_fixed24(real value)
{
	if (value < -1.0f)
	{
		value = -1.0f;
local_0:
		return 0x1000000 - (long)sound_dsp_scale_negative_fraction(value);
	}
	if (value > 1.0f)
	{
		value = 1.0f;
		return (long)sound_dsp_scale_positive_fraction(value);
	}
	if (value >= 0.0f)
	{
		return (long)sound_dsp_scale_positive_fraction(value);
	}
	goto local_0;
}
