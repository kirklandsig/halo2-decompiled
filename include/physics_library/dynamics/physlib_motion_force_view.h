/* The motion of a body with a diagonal inertia, seen with the force and the torque that wait for the next update. */

#ifndef PHYSLIB_MOTION_FORCE_VIEW_H
#define PHYSLIB_MOTION_FORCE_VIEW_H

#include "physlib_diagonal_motion.h"
#include "layout_checks.h"

// This view of c_physlib_diagonal_inertia_motion has the force and the torque that wait for the next update. Its
// diagonal is one vector here.
class c_physlib_motion_force_view : public c_motion_fields
{
public:
	__m128 saved_linear;
	__m128 saved_angular;
	__m128 diagonal; /* Three inverse moments in body axes and the inverse mass. */
	__m128 force;
	__m128 torque; /* The fourth lane flags pending torque. */

	/* Accumulates the force and the torque from its world point of application about the center of mass. */
	void add_force_at(__m128 const &added_force, __m128 const &point);

	/* Moves the body to the requested fraction of its last step. It uses the saved velocities to rewind
	   to the start and advance by fraction times delta_time. delta_time is the full step in seconds.
	   The fraction is not clamped. */
	void interpolate_sweep(float fraction, float delta_time);
};
CHECK_SIZE(c_physlib_motion_force_view, 0x110);
CHECK_OFFSET(c_physlib_motion_force_view, force, 0xf0);
CHECK_OFFSET(c_physlib_motion_force_view, torque, 0x100);

#endif
