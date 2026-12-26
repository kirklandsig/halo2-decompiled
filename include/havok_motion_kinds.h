/* The kinds of motion a body's description can ask for. Any-dynamic lets the inertia choose between
   sphere and diagonal inertia. Keyframed and fixed motions write the same body kind to the solver as
   the others. */

#ifndef HAVOK_MOTION_KINDS_H
#define HAVOK_MOTION_KINDS_H

enum e_havok_motion_kind
{
	_havok_motion_kind_any_dynamic = 1,
	_havok_motion_kind_sphere = 2,
	_havok_motion_kind_scaled_sphere = 3,
	_havok_motion_kind_diagonal_inertia = 4,
	_havok_motion_kind_mean_velocity = 5,
	_havok_motion_kind_keyframed = 6,
	_havok_motion_kind_fixed = 7
};

#endif
