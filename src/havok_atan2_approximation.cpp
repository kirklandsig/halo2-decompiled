// @flags /O2 /GL-
// Havok (third-party physics library): a fast arctangent of two arguments, with which the hinge and ragdoll
// constraints measure their angles.
#include "angles.h"
#include <math.h>

#define k_pi 3.1415927f
#define k_atan2_quadratic_coefficient 0.121079f
#define k_atan2_cubic_coefficient 0.09352282f
#define k_atan2_denominator_epsilon 1.1920928955078125e-7f

// Returns the angle of the vector (cosine, sine) in radians from minus pi to pi.
// A cubic approximates the arctangent of the smaller absolute coordinate divided by the larger.
// A small addition to the denominator makes (0, 0) give zero.
// For vectors of about unit length the error stays below 0.006 radians.
// @retail 0x3725e0
float __cdecl havok_approximate_atan2(float sine, float cosine)
{
	float abs_y = (float)fabs(sine);
	float abs_x = (float)fabs(cosine);
	float ratio, angle;
	if (abs_y <= abs_x)
	{
		ratio = abs_y / (abs_x + k_atan2_denominator_epsilon);
		angle = (ratio - k_atan2_quadratic_coefficient * ratio * ratio)
			- ratio * ratio * ratio * k_atan2_cubic_coefficient;
	}
	else
	{
		ratio = abs_x / (abs_y + k_atan2_denominator_epsilon);
		angle = k_half_pi - ((ratio - k_atan2_quadratic_coefficient * ratio * ratio)
			- ratio * ratio * ratio * k_atan2_cubic_coefficient);
	}
	if (cosine < 0.0f)
		angle = k_pi - angle;
	if (sine < 0.0f)
		angle = -angle;
	return angle;
}
