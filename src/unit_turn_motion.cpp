// @flags /O2 /Ob1 /arch:SSE /Gr
/* UNIT_TURN_MOTION.CPP: a three-phase motion stepped for a time.

The file is built /Ob1. Retail keeps this body out of line at both of its
sites (the `call unit_turn_motion_step` at 0xc7e73 and 0xc7e9c in unit_turn_direction_within_limits), where the
same 227 bytes in an /Ob2 file are expanded at both. */

#include "unit_motion.h"

/* advances a position and velocity along the motion for a time; whether
   time remains after its last phase. The time is declared ahead of the
   position and the velocity: retail's two calls load the velocity (xmm4),
   the position (xmm5) and then the time (xmm3), last to first. */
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
