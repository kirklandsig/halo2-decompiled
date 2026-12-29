// @flags /O2 /Ob1 /arch:SSE /Gr
/* One step of the motion by which a unit turns its aim: speed up, coast, brake. It is applied to the yaw
   and to the pitch by unit_turn_direction_within_limits. unit_turn_motion_step has its own file
   and build flags to match the original's code, which calls it instead of expanding it in place. */

#include "unit_motion.h"

/* Advance the signed angle from the target and its angular velocity, returning true if the motion
   is already marked done or time remains after braking. Time is in seconds. A motion already
   marked done copies both inputs unchanged. Keep the output parameters in this order, to match the original's code. */
// @retail 0xc7750
bool unit_turn_motion_step(s_unit_turn_motion const *motion, real time, real position, real velocity, real *out_velocity,
	real *out_position)
{
	real integrated_position = position;
	real integrated_velocity = velocity;
	bool result = motion->done;

	if (!result && time > 0.0f)
	{
		real after_accel = time;

		// During acceleration the angle changes at the average angular velocity.
		if (motion->ramp_up_duration > 0.0f)
		{
			real step = time > motion->ramp_up_duration ? motion->ramp_up_duration : time;
			real change = motion->acceleration * step;

			integrated_position = (change * 0.5f + integrated_velocity) * step + integrated_position;
			integrated_velocity = change + integrated_velocity;
			after_accel = time - step;
		}
		// The turn coasts at the speed reached so far.
		if (after_accel > 0.0f)
		{
			real after_coast = after_accel;

			if (motion->coast_time > 0.0f)
			{
				real step = after_accel > motion->coast_time ? motion->coast_time : after_accel;

				integrated_position = step * integrated_velocity + integrated_position;
				after_coast = after_accel - step;
			}
			// Any time left in the tick goes toward braking.
			if (after_coast > 0.0f)
			{
				real after_decel = after_coast;

				if (motion->braking_duration > 0.0f)
				{
					real step = after_coast > motion->braking_duration ? motion->braking_duration : after_coast;
					real change = motion->deceleration * step;

					integrated_position = (change * 0.5f + integrated_velocity) * step + integrated_position;
					integrated_velocity = change + integrated_velocity;
					after_decel = after_coast - step;
				}
				if (after_decel > 0.0f)
				{
					result = true;
				}
			}
		}
	}
	*out_position = integrated_position;
	*out_velocity = integrated_velocity;
	return result;
}
