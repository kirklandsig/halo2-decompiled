/* Directional lighting uses up to four bands of real spherical harmonics, with 16 coefficients per color. */

#ifndef SPHERICAL_HARMONICS_H
#define SPHERICAL_HARMONICS_H

#include "base_definitions.h"

union vector3f;

/* Write order squared coefficients per color for a unit direction. The caller must keep order at most 4.
   Red is required. Green and blue may be NULL. Always returns true. */
bool __fastcall spherical_harmonics_evaluate_directional_light(
	vector3f const *direction, dword order, real red, real green, real blue, real *red_result,
	real *green_result, real *blue_result);

#endif
