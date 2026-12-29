/* Directional lighting uses up to four bands of real spherical harmonics, with 16 coefficients per color. */

#ifndef SPHERICAL_HARMONICS_H
#define SPHERICAL_HARMONICS_H

#include "base_definitions.h"

union vector3f;

/* Computes the coefficients of a light of the given color from a unit direction.
   order counts bands and must be at most 4. Each output takes order * order coefficients.
   red_result is required. green_result and blue_result may be NULL. Always returns true. */
bool __fastcall spherical_harmonics_evaluate_directional_light(
	vector3f const *direction, dword order, real red, real green, real blue, real *red_result,
	real *green_result, real *blue_result);

#endif
