// Checks how sound_dsp_encode_fixed24 converts a sound effect's parameter to signed fixed point.
// The original multiplies in assembly that leaves the result on the x87 stack and has no return statement.
// The port multiplies in C++.
// The negative range has one more step than the positive range. The test covers inputs beyond both ends.
// @part a differ: a sound effect's parameter

#include "../../../src/sound/sound_dsp_fixed_point.cpp"
#include "numbers.h"

static void port_test(void)
{
	long const modulus = 1L << 24;
	double const negative_scale = -8388608.0;
	double const positive_scale = 8388607.0;

	for (int i = 0; i <= 100000; i++)
	{
		real value = (real)(i - 50000) * (1.0f / 40000.0f);
		real clamped = value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
		long console = clamped < 0.0f ?
			modulus - (long)(clamped * negative_scale) : (long)(clamped * positive_scale);

		port_put('a', true, console, sound_dsp_encode_fixed24(value));
		/* Clear any values the assembly version leaves on the x87 stack. */
		__asm { fninit }
	}
}
