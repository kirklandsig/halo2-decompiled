/* Angle constants and subtraction in radians. Subtraction adjusts the difference by at most one turn.
   AI tables step by pi/4 radians between octants and pi/2 between cardinal directions. */

#ifndef ANGLES_H
#define ANGLES_H

#include "base_definitions.h"

#define k_radians_per_degree 0.017453292f
#define k_quarter_pi 0.7853982f
#define k_half_pi 1.5707964f
#define k_cosine_30_degrees 0.8660254f
#define k_cosine_45_degrees 0.70710677f
#define k_radians_per_turn 6.2831855f

/* Subtracts reference_angle from angle in radians and adjusts by at most one turn.
   For inputs within one turn of each other the result is in (-pi, pi]. */
real __fastcall angle_subtract_wrapped(real angle, real reference_angle);

#endif
