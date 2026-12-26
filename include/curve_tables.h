/* The curves of the game as tables of 1024 samples, where the bytes 0 to 255 stand for 0 to 1: periodic
   ones, such as waves and noise, and transitions from 0 to 1. */

#ifndef CURVE_TABLES_H
#define CURVE_TABLES_H

#include "base_definitions.h"

/* The periodic curves. A regular one has one cycle in a unit of input. */
enum e_periodic_curve
{
	_periodic_curve_one = 0,  /* always 1 */
	_periodic_curve_zero,     /* always 0 */
	_periodic_curve_cosine,
	_periodic_curve_cosine_variable,  /* its period changes, as do those of the next two with this word */
	_periodic_curve_triangle,
	_periodic_curve_triangle_variable,
	_periodic_curve_ramp,
	_periodic_curve_ramp_variable,
	_periodic_curve_noise_rough,
	_periodic_curve_noise,
	_periodic_curve_noise_smooth,
	_periodic_curve_sudden_drops,  /* a rise that gets faster and drops to 0 at irregular times */
	k_periodic_curve_count
};

/* The transitions from 0 to 1 */
enum e_transition_curve
{
	_transition_curve_linear = 0,
	_transition_curve_square_root,
	_transition_curve_fourth_root,
	_transition_curve_square,
	_transition_curve_fourth_power,
	_transition_curve_cosine,  /* slow at both ends */
	_transition_curve_one,     /* always 1 */
	_transition_curve_zero,    /* always 0 */
	k_transition_curve_count
};

/* For nonnegative input the result lies between 0 and 1. */
real __fastcall curve_evaluate_periodic(short curve, real input);

/* Clamps input to [0, 1]. */
real __fastcall curve_evaluate_transition(real input, short curve);

#endif
