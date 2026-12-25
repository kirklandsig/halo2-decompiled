/* Real spherical harmonics up to order 4, which has 16 coefficients: the values of the basis functions in
   a direction, and the coefficients of a directional light. */

#ifndef SPHERICAL_HARMONICS_H
#define SPHERICAL_HARMONICS_H

#include "base_definitions.h"

union vector3f;

/* Gives the order * order coefficients of a directional light for each color. order is at most 4. */
bool __fastcall spherical_harmonics_evaluate_directional_light(
	vector3f const *direction, dword order, real red, real green, real blue, real *red_result,
	real *green_result, real *blue_result);

#endif
