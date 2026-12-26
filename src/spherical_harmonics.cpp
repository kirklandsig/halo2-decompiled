// @flags /O2 /Gr /arch:SSE
/* Real spherical harmonics, with which the game stores how much light arrives from every direction: the values of the
   basis functions in one direction, and the coefficients of a directional light. The functions come in bands, one in
   the first, three in the second, five in the third and seven in the fourth. An order counts bands, so order 4, the
   highest here, has 16 coefficients. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include "spherical_harmonics.h"

enum
{
	k_linear_order = 2,
	k_quadratic_order = 3,
	k_spherical_harmonics_maximum_order = 4,
	k_spherical_harmonics_maximum_coefficients =
		k_spherical_harmonics_maximum_order * k_spherical_harmonics_maximum_order
};

#define k_spherical_harmonics_pi 3.1415927f

/* The next larger float after k_spherical_harmonics_pi. The original's code has both. */
#define k_directional_light_pi 3.141593f

/* The light that a matte surface facing the light collects from two bands, and from three, as a part of pi. The fourth
   band adds nothing to matte surfaces. Dividing by it gives such a surface exactly the light's color. */
#define k_linear_light_normalization 0.75f
#define k_higher_order_light_normalization 1.0625f

/* Writes the values of the spherical harmonic basis functions in the given direction to result.
   Always writes at least four values, even for a lower order, and at most sixteen.
   The arithmetic is done in this order to match the original's code. */
// @retail 0x143360
void spherical_harmonics_evaluate_direction(vector3f const *direction, dword order, real *result)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	real inverse_sqrt_pi = (real)(1.0f / sqrt(k_spherical_harmonics_pi));
	real sqrt3 = (real)sqrt(3.0);
	real band1 = sqrt3 * inverse_sqrt_pi;

	result[0] = inverse_sqrt_pi * 0.5f;
	result[1] = band1 * y * -0.5f;
	result[2] = band1 * z * 0.5f;
	result[3] = band1 * x * -0.5f;

	// The five quadratic terms reuse products of the direction components.
	if (order > k_linear_order)
	{
		real sqrt15 = sqrtf(15.0f);
		real band2 = sqrt15 * inverse_sqrt_pi;
		real xy = y * x;
		real xx = x * x;
		real yy = y * y;
		real xx_minus_yy = xx - yy;
		real zz = z * z;

		result[4] = xy * band2 * 0.5f;
		result[5] = band2 * z * y * -0.5f;
		real sqrt5 = (real)sqrt(5.0);
		result[6] = sqrt5 * (zz * 3.0f - 1.0f) * inverse_sqrt_pi * 0.25f;
		real quadratic_xz = z * x;
		quadratic_xz *= band2;
		result[7] = quadratic_xz * -0.5f;
		result[8] = xx_minus_yy * sqrt15 * inverse_sqrt_pi * 0.25f;

		// The seven cubic terms complete the fourth order.
		if (order > k_quadratic_order)
		{
			real sqrt2 = (real)sqrt(2.0);
			real sqrt35 = (real)sqrt(35.0);
			real band3_35 = sqrt35 * sqrt2;
			real five_zz = zz * 5.0f;
			real sqrt105 = (real)sqrt(105.0);
			real sqrt21 = (real)sqrt(21.0);
			real band3_21 = sqrt21 * sqrt2;
			result[9] = (xx * 3.0f - yy) * band3_35 * inverse_sqrt_pi * y * -0.125f;
			result[10] = xy * sqrt105 * inverse_sqrt_pi * z * 0.5f;
			real sqrt7 = (real)sqrt(7.0);
			result[12] = sqrt7 * (five_zz - 3.0f) * inverse_sqrt_pi * z * 0.25f;
			real xx_minus_3yy = xx - yy * 3.0f;
			result[11] = (five_zz - 1.0f) * band3_21 * inverse_sqrt_pi * y * -0.125f;
			real cubic_x = inverse_sqrt_pi * x;
			cubic_x *= five_zz - 1.0f;
			cubic_x *= band3_21;
			result[13] = cubic_x * -0.125f;
			real cubic_difference = inverse_sqrt_pi * z;
			cubic_difference *= sqrt105;
			cubic_difference *= xx_minus_yy;
			result[14] = cubic_difference * 0.25f;
			result[15] = xx_minus_3yy * band3_35 * inverse_sqrt_pi * x * -0.125f;
		}
	}
}

// Computes the spherical harmonic coefficients of a directional light, order * order for each color that has an
// output. Only the red output is required. The caller must keep order at most 4. Always returns true.
// @retail 0x146020
bool spherical_harmonics_evaluate_directional_light(vector3f const *direction, dword order, real red, real green, real blue,
	real *red_result, real *green_result, real *blue_result)
{
	real coefficients[k_spherical_harmonics_maximum_coefficients];
	real normalization;
	real scale;
	dword count;
	dword i;

	spherical_harmonics_evaluate_direction(direction, order, coefficients);
	normalization = k_linear_light_normalization;
	if (order > k_linear_order)
	{
		normalization = k_higher_order_light_normalization;
	}
	normalization = k_directional_light_pi / normalization;
	count = order * order;

	scale = normalization * red;
	for (i = 0; i < count; i++)
	{
		red_result[i] = coefficients[i] * scale;
	}
	if (green_result)
	{
		scale = normalization * green;
		for (i = 0; i < count; i++)
		{
			green_result[i] = coefficients[i] * scale;
		}
	}
	if (blue_result)
	{
		scale = normalization * blue;
		for (i = 0; i < count; i++)
		{
			blue_result[i] = coefficients[i] * scale;
		}
	}
	return true;
}
