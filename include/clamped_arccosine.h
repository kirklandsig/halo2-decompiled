/* The arccosine for a cosine that may lie a little outside its range. */

#ifndef CLAMPED_ARCCOSINE_H
#define CLAMPED_ARCCOSINE_H

#include "base_definitions.h"

/* Clamps the cosine to [-1, 1] and returns the angle in radians from zero to pi. */
real __fastcall arccosine_clamped(real cosine);

#endif
