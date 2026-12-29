/* The kinds of motion a body's description can ask for.
   Sphere motion uses one moment of inertia for all axes. Diagonal motion uses one per body axis.
   Both advance the body at the solver's mean velocities and then take its final velocities.
   _physlib_motion_kind_scaled_sphere and _physlib_motion_kind_mean_velocity are the sphere and
   diagonal variants that keep the mean velocities.
   At creation, any-dynamic uses the inertia
   to choose between sphere and diagonal motion. On an update, the same request keeps the current
   dynamic motion or restores the saved one. Without either, the motion stays unchanged.
   Keyframed bodies follow prescribed velocities. Fixed bodies stay in place.
   All motions write k_physlib_solver_body_kind to the solver. It marks a body record in the list. */

#ifndef PHYSLIB_MOTION_KINDS_H
#define PHYSLIB_MOTION_KINDS_H

enum e_physlib_motion_kind
{
	_physlib_motion_kind_any_dynamic = 1,
	_physlib_motion_kind_sphere = 2,
	_physlib_motion_kind_scaled_sphere = 3,
	_physlib_motion_kind_diagonal_inertia = 4,
	_physlib_motion_kind_mean_velocity = 5,
	_physlib_motion_kind_keyframed = 6,
	_physlib_motion_kind_fixed = 7
};

#endif
