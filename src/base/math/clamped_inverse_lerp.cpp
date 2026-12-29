// @flags /O2 /Ob1 /arch:SSE /Gr
/* The place of a number between two others, as a fraction from 0 to 1. */

#include <math.h>
#include "clamped_inverse_lerp.h"

// Returns the fraction of the way from start to end at which sample lies, clamped to [0, 1].
// The inline declaration supplies a copy here. Calls stay out of line to match the original's code.
inline __declspec(noinline) real real_inverse_lerp_clamped(real start, real end, real sample, bool rising_step);

// Returns the fraction of the way from start to end at which sample lies, clamped to the unit interval.
// For nearly equal endpoints, a rising step returns one at or above start and a falling step strictly below it.
// @retail 0x12aff0
real real_inverse_lerp_clamped(real start, real end, real sample, bool rising_step)
{
	real fraction;
	if (!(k_minimum_interpolation_range > fabs(start - end)))
		fraction = (sample - start) / (end - start);
	else
		fraction = (start > sample) == rising_step ? 0.0f : 1.0f;
	if (fraction < 0.0f)
		fraction = 0.0f;
	else if (fraction > 1.0f)
		fraction = 1.0f;
	return fraction;
}
