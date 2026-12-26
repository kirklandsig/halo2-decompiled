/* Force callbacks and sweep interpolation use these fields of a 0x110-byte motion.
   The diagonal inertia motion saves both velocities so it can reconstruct a pose within the step. */

#ifndef HAVOK_MOTION_FORCE_VIEW_H
#define HAVOK_MOTION_FORCE_VIEW_H
#include "havok_motion_integration.h"

/* The diagonal motion shares these fields with its force and sweep callbacks. */
class c_havok_motion_force_view : public c_motion_fields
{
public:
	__m128 saved_linear;
	__m128 saved_angular;
	__m128 inverse_inertia; /* Three inverse moments in body axes and the inverse mass. */
	__m128 force;
	__m128 torque; /* The fourth lane flags pending torque. */

	/* Accumulate force and the torque from its world point of application about the centre of mass. */
	void add_force_at(__m128 const &added_force, __m128 const &point);

	/* Rewind the stored fraction and advance by fraction times delta_time in seconds. No clamping. */
	void interpolate_sweep(float fraction, float delta_time);
};

#endif
