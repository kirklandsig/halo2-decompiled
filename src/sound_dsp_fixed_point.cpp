// @flags /O2 /Ob1 /arch:SSE /Gr
/* Converts numbers to the signed 24 bit fixed-point fractions that the effects of the sound processor take as
   parameters. */

#include "base_definitions.h"
#include "sound_dsp_fixed_point.h"

enum
{
	k_fixed24_modulus = 0x1000000
};

const real g_sound_dsp_fixed24_negative_scale = -8388608.0f;
const real g_sound_dsp_fixed24_positive_scale = 8388607.0f;

#if GAME_BUILD
/* Scale a fraction to its magnitude in 24-bit fixed-point steps. The negative side has 8388608 steps
   from zero to -1. The positive side has 8388607 steps from zero to 1.
   The original's assembly leaves the result on the stack of the floating-point unit, which some
   compilers reject. The PC version multiplies in C++. The product of two reals is exact in a double,
   so the numbers are the same. */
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

// Encodes a fraction in signed 24-bit fixed point for the sound processor, limiting it to -1 through 1.
// A negative magnitude below one step truncates to zero before subtraction, so the full return value
// is 0x1000000. Keep the jump to the shared negative conversion.
// @retail 0x2221d0
long sound_dsp_encode_fixed24(real fraction)
{
	if (fraction < -1.0f)
	{
		fraction = -1.0f;
encode_negative:
		return k_fixed24_modulus - (long)sound_dsp_scale_negative_fraction(fraction);
	}
	if (fraction > 1.0f)
	{
		fraction = 1.0f;
		return (long)sound_dsp_scale_positive_fraction(fraction);
	}
	if (fraction >= 0.0f)
	{
		return (long)sound_dsp_scale_positive_fraction(fraction);
	}
	goto encode_negative;
}
