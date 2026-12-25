// @flags /O2 /GL-
// Havok (third-party physics library): a fast arctangent of two arguments, with which the hinge and ragdoll
// constraints measure their angles.
#include "angles.h"
#include <math.h>

// Returns the angle of (x, y) in radians from minus pi to pi. The cubic uses the smaller absolute
// coordinate divided by the larger, with a small addition to the denominator so (0, 0) gives zero.
// For vectors of about unit length the error stays below 0.006 radians.
// @retail 0x3725e0
float __cdecl havok_approximate_atan2(float y, float x)
{
	float ay = (float)fabs(y);
	float ax = (float)fabs(x);
	float ratio, angle;
	if (ay <= ax)
	{
		ratio = ay / (ax + 1.1920928955078125e-7f);
		angle = (ratio - 0.12107899785041809f * ratio * ratio)
			- ratio * ratio * ratio * 0.0935228168964386f;
	}
	else
	{
		ratio = ax / (ay + 1.1920928955078125e-7f);
		angle = k_half_pi - ((ratio - 0.12107899785041809f * ratio * ratio)
			- ratio * ratio * ratio * 0.0935228168964386f);
	}
	if (x < 0.0f)
		angle = 3.1415927410125732f - angle;
	if (y < 0.0f)
		angle = -angle;
	return angle;
}
