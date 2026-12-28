// @flags /O2 /Gr /arch:SSE
/* Moves a number or a direction toward its target with limits on speed and acceleration. This smooths
   weapon sway, device movement and changes in aim. */

#include "base_definitions.h"
#include "globals.h"
#include "vector_products.h"
#include <math.h>
#include "motion_smoothing.h"
#include "vector_magnitudes.h"
#include "clamped_arccosine.h"

// Moves position toward target for one time step and returns true if it snaps to the target and stops.
// The step uses limits on speed and acceleration. On success, position is the target clamped to the
// interval from lo to hi and velocity is zero. With wrap set, the interval is a circle, such as a
// full turn, and the shorter way around it counts.
// @retail 0x11eed0
bool real_approach_with_acceleration(
	real *position,
	real *velocity,
	real target,
	real time_step,
	real speed_limit,
	real acceleration_limit,
	bool wrap,
	real lo,
	real hi)
{
	real initial_velocity = *velocity;
	real initial_position = *position;
	real speed_limit_squared = speed_limit * speed_limit;
	real distance = target - initial_position;
	bool reached = false;
	real snap_distance;
	real accel;
	real next_velocity;
	real next_position;

	// Wrap the distance to the shorter path around the interval.
	if (wrap)
	{
		real half_range = (hi - lo) * 0.5f;
		if (distance > half_range)
		{
			distance -= half_range * 2.f;
		}
		else if (0.f - half_range > distance)
		{
			distance = half_range * 2.f + distance;
		}
	}

	// The snap distance is the smaller of two: the way of one step at the speed limit, and the acceleration limit
	// times the square of the step. The target is within reach if it lies no farther than this from the position
	// predicted at the current velocity.
	real acceleration_margin = time_step * time_step * acceleration_limit;
	snap_distance = time_step * speed_limit;
	if (!(acceleration_margin > snap_distance))
	{
		snap_distance = acceleration_margin;
	}

	// Snap to the clamped target and stop if the predicted position is within reach.
	if (snap_distance >= (real)fabs(distance - initial_velocity * time_step))
	{
		next_velocity = 0.f;
		next_position = target;
		if (lo > next_position)
		{
			next_position = lo;
		}
		else if (next_position > hi)
		{
			next_position = hi;
		}
		reached = true;
	}
	else
	{
		/* Before the speed cap, the stopping speed satisfies v * v = 2 * acceleration * |distance|.
		   The product appears twice to match the original's code. */
		real desired_velocity = fabs(distance) * acceleration_limit * 2.0f >= speed_limit_squared ? speed_limit :
			(real)sqrt(fabs(distance) * acceleration_limit * 2.0f);
		if (0.f > distance)
		{
			desired_velocity = 0.f - desired_velocity;
		}

		// Limit the acceleration toward the desired velocity, then advance velocity and position.
		accel = (desired_velocity - initial_velocity) / time_step;
		if ((real)fabs(accel) > acceleration_limit)
		{
			long sign = accel != 0.f ? (0.f > accel ? -1 : 1) : 0;
			accel = (real)sign * acceleration_limit;
		}

		{
			real velocity_change = accel * time_step;
			next_velocity = velocity_change + initial_velocity;
			// The average velocity of this step would be the new velocity less half the change.
			// The original adds the half instead.
			next_position = (velocity_change * 0.5f + next_velocity) * time_step + initial_position;
		}

		// Wrap and clamp the stepped position into the interval.
		if (wrap)
		{
			if (lo > next_position)
			{
				next_position = hi - lo + next_position;
			}
			else if (next_position > hi)
			{
				next_position = next_position - (hi - lo);
			}
		}
		if (lo > next_position)
		{
			next_position = lo;
		}
		else if (next_position > hi)
		{
			next_position = hi;
		}
	}
	*velocity = next_velocity;
	*position = next_position;
	return reached;
}

/* Adds direction times distance to position. The step length stays in double precision
   to match the original's code. */
static __forceinline void vector3f_add_scaled_by_double(vector3f *position, vector3f const *direction, double distance)
{
	position->i = direction->i * distance + position->i;
	position->j = direction->j * distance + position->j;
	position->k = direction->k * distance + position->k;
}

// Turns the forward direction toward the target with limits on angular speed and acceleration.
// The caller can carry angular velocity between ticks. From rest, exactly opposite directions can stall the turn.
// When both limits are nonpositive, the direction snaps to the target.
// @retail 0x11f0d0
void vector3f_turn_with_acceleration(
	vector3f *forward,
	vector3f const *target,
	real time_step,
	vector3f *angular_velocity,
	real speed_limit,
	real acceleration_limit)
{
	vector3f desired_velocity;
	vector3f velocity_delta;
	real cosine_angle;
	real angle;
	real velocity_step;
	real delta_length_squared;
	real rotation_angle;

	if (0.f >= acceleration_limit && 0.f >= speed_limit)
	{
		*angular_velocity = *g_real_math_zero_vector3d;
		*forward = *target;
		return;
	}

	// Compute the desired angular velocity along the rotation axis toward target.
	cosine_angle = forward->i * target->i + (target->j * forward->j + target->k * forward->k);
	cosine_angle = cosine_angle < -1.f ? -1.f : cosine_angle > 1.f ? 1.f : cosine_angle;
	angle = arccosine_clamped(cosine_angle);
	// Reuse angle for the squared stopping speed, twice the angular distance times the acceleration limit.
	angle = angle * acceleration_limit;
	angle = angle + angle;
	real desired_speed = angle >= speed_limit * speed_limit ? speed_limit : (real)sqrt(angle);

	cross3f(forward, target, &desired_velocity);
	vector3f_normalize_get_length(&desired_velocity);

	desired_velocity.i = desired_velocity.i * desired_speed;
	desired_velocity.j = desired_velocity.j * desired_speed;
	desired_velocity.k = desired_velocity.k * desired_speed;

	// The angular velocity moves one acceleration step toward the desired one. A change of less than about
	// 2.2 steps (the square root of 5) is taken whole. If the desired speed is then below one step, the turn
	// ends on the target.
	velocity_delta.i = desired_velocity.i - angular_velocity->i;
	velocity_delta.j = desired_velocity.j - angular_velocity->j;
	velocity_delta.k = desired_velocity.k - angular_velocity->k;
	delta_length_squared = velocity_delta.k * velocity_delta.k + velocity_delta.j * velocity_delta.j +
		velocity_delta.i * velocity_delta.i;
	velocity_step = time_step * acceleration_limit;

	if (velocity_step * velocity_step * 5.f > delta_length_squared)
	{
		if (velocity_step > desired_speed)
		{
			*angular_velocity = *g_real_math_zero_vector3d;
			*forward = *target;
			return;
		}
		*angular_velocity = desired_velocity;
	}
	else
	{
		vector3f_add_scaled_by_double(angular_velocity, &velocity_delta, velocity_step / sqrt(delta_length_squared));
	}

	// Rotate forward about angular_velocity for this time step.
	vector3f rotation_axis = *angular_velocity;
	rotation_angle = vector3f_normalize_get_length(&rotation_axis) * time_step;
	if (rotation_angle != 0.f)
	{
		real sine = (real)sin(rotation_angle);
		real cosine = (real)cos(rotation_angle);
		real dot = (forward->i * rotation_axis.i +
			(forward->j * rotation_axis.j + forward->k * rotation_axis.k)) * (1.f - cosine);
		real cross_j = forward->k * rotation_axis.i - forward->i * rotation_axis.k;
		real cross_k = forward->i * rotation_axis.j - forward->j * rotation_axis.i;
		real cross_i = forward->j * rotation_axis.k - forward->k * rotation_axis.j;
		forward->i = forward->i * cosine + rotation_axis.i * dot - cross_i * sine;
		forward->j = forward->j * cosine + rotation_axis.j * dot - cross_j * sine;
		forward->k = forward->k * cosine + rotation_axis.k * dot - cross_k * sine;
		vector3f_normalize_get_length(forward);
	}
}
