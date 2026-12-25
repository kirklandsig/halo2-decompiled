// @flags /O2 /Ob1 /arch:SSE /Gr
/* Converts numbers to the signed 24 bit fixed-point fractions that the effects of the sound processor take as
   parameters. */

#include "base_definitions.h"
#include "sound_dsp_fixed_point.h"

#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

const real g_sound_dsp_fixed24_negative_scale = -8388608.0f;
const real g_sound_dsp_fixed24_positive_scale = 8388607.0f;

#if GAME_BUILD
/* The original's functions below are assembly that leaves the result on the stack of the float unit, which
   not every compiler accepts. The PC version multiplies in C++. The product of two reals is exact in a
   double, so the numbers are the same. */
PRIVATE __forceinline double sound_dsp_scale_negative_fraction(real fraction)
{
	return (double)fraction * g_sound_dsp_fixed24_negative_scale;
}

PRIVATE __forceinline double sound_dsp_scale_positive_fraction(real fraction)
{
	return (double)fraction * g_sound_dsp_fixed24_positive_scale;
}
#else
PRIVATE __forceinline double sound_dsp_scale_negative_fraction(real fraction)
{
	__asm
	{
		fld fraction
		fmul g_sound_dsp_fixed24_negative_scale
	}
}

PRIVATE __forceinline double sound_dsp_scale_positive_fraction(real fraction)
{
	__asm
	{
		fld fraction
		fmul g_sound_dsp_fixed24_positive_scale
	}
}
#endif

// Limits a value to -1 to 1 and encodes it in the low 24 bits: 1 is 0x7fffff and -1 is 0x800000. A negative
// value too small for one step gives 0x1000000, as in the original. The jump into the first branch matches
// the original's code.
// @retail 0x2221d0
long sound_dsp_encode_fixed24(real value)
{
	if (value < -1.0f)
	{
		value = -1.0f;
encode_negative:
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
	goto encode_negative;
}
