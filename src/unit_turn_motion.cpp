// @flags /O2 /Ob1 /arch:SSE /Gr
/* One step of the motion by which a unit turns its aim: speed up, coast, brake. It is applied to the yaw
   and to the pitch by unit_turn_direction_within_limits. The function has a file of its own, with its own
   build flags, to match the original's code, which calls it instead of expanding it in place. */

#include "unit_motion.h"

/* Moves a position and velocity along the motion for a time in seconds. Returns true when the motion is
   over: it was marked done before, or time is left after its last phase. A motion that is done leaves both
   values as they are. The order of the parameters is written this way to match the original's code. */
// @retail 0xc7750
bool unit_turn_motion_step(s_unit_motion const *motion, real time, real position, real velocity, real *out_velocity,
	real *out_position)
{
	real integrated_position = position;
	real integrated_velocity = velocity;
	bool result = motion->done;

	if (!result && time > 0.0f)
	{
		real after_accel = time;

		if (motion->ramp_up_duration > 0.0f)
		{
			real step = time > motion->ramp_up_duration ? motion->ramp_up_duration : time;
			real change = motion->acceleration * step;

			integrated_position = (change * 0.5f + integrated_velocity) * step + integrated_position;
			integrated_velocity = change + integrated_velocity;
			after_accel = time - step;
		}
		if (after_accel > 0.0f)
		{
			real after_coast = after_accel;

			if (motion->coast_time > 0.0f)
			{
				real step = after_accel > motion->coast_time ? motion->coast_time : after_accel;

				integrated_position = step * integrated_velocity + integrated_position;
				after_coast = after_accel - step;
			}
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
