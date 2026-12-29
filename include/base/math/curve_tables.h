/* Waves, noise and transitions sampled from tables of 1024 bytes. Each byte maps from 0..255 to 0..1. */

#ifndef CURVE_TABLES_H
#define CURVE_TABLES_H

#include "base_definitions.h"

/* The regular waves have one cycle per unit of input, 28 in a table. The samples fall on different points of each
   cycle, so successive cycles differ slightly. The variable waves change period within the table. */
enum e_periodic_curve
{
	_periodic_curve_one = 0,  /* always 1 */
	_periodic_curve_zero,     /* always 0 */
	_periodic_curve_cosine,
	_periodic_curve_cosine_variable,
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

/* Transition curves for a fraction of the way through an effect. */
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

/* Interpolates the periodic table, wrapping every 28 units. Nonnegative input gives a value in [0, 1].
   A negative fractional sample position can give a result outside that range. */
real __fastcall curve_evaluate_periodic(short curve, real input);

/* Clamps input to [0, 1] and returns the transition value in the same range. Linear returns the clamped input. */
real __fastcall curve_evaluate_transition(real value, short curve);

#endif
