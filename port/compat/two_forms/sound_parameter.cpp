// Checks how sound_dsp_encode_fixed24 converts a sound effect's parameter to signed fixed point.
// The negative range has one more step than the positive range. The test covers inputs beyond both ends.
// @part a differ: a sound effect's parameter

#include "../../../src/sound_dsp_fixed_point.cpp"
#include "numbers.h"

static void port_test(void)
{
	for (int i = 0; i <= 100000; i++)
	{
		real value = (real)(i - 50000) * (1.0f / 40000.0f);
		real clamped = value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
		long console = clamped < 0.0f ?
			0x1000000 - (long)((double)clamped * -8388608.0) : (long)((double)clamped * 8388607.0);

		port_put('a', true, console, sound_dsp_encode_fixed24(value));
		/* Clear any values the assembly version leaves on the x87 stack. */
		__asm { fninit }
	}
}
