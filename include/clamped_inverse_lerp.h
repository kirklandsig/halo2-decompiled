/* The place of a number between two others, as a fraction from 0 to 1. */

#ifndef CLAMPED_INVERSE_LERP_H
#define CLAMPED_INVERSE_LERP_H

#include "base_definitions.h"

#define k_minimum_interpolation_range 0.0001f

/* Returns the fraction of the way from start to end at which sample lies, clamped to [0, 1].
   For spans shorter than 0.0001, rising_step gives 1 at or above start and 0 below.
   A falling step reverses those values. */
real __fastcall real_inverse_lerp_clamped(real start, real end, real sample, bool rising_step);

#endif
