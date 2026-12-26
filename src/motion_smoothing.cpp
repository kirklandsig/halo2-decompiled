// @flags /O2 /Gr /arch:SSE
/* Speed and acceleration limits smooth weapon sway, device movement and changes in aim.
   The packing routines convert values in known ranges to and from small integers. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "vector_products.h"
#include "box_points.h"
#include <math.h>
#include "motion_smoothing.h"
#include "render_light_setup.h"
#include "clamped_arccosine.h"

// With wrapping enabled, the shorter distance around the interval sets the desired velocity.
// A snap returns true, clamps the target to the interval and sets velocity to zero.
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

	// The smaller of the speed and acceleration limits on displacement sets the snap distance
	// on either side of the position predicted at the current velocity.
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
			// The original adds half the velocity change to the new velocity for this step.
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

/* This helper keeps the step length in double precision to match the original's code. */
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

	// Move angular_velocity toward the desired velocity, snapping when close enough to stop.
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

// For values in range, rounding down keeps the decoded value at or below the input.
// Ranges no wider than 0.0001 encode as zero.
// @retail 0x11f470
byte real_pack_byte_rounded_down(real lo, real hi, real value)
{
	real range = hi - lo;
	byte result = 0;

	if (range > 0.0001f)
	{
		result = (byte)((value - lo) / range * 255.f);
		while (result > 0)
		{
			real decoded;
			if (result == 255)
			{
				decoded = hi;
			}
			else
			{
				decoded = range * ((real)result * (1.f / 255.f)) + lo;
			}
			if (!(decoded > value))
			{
				break;
			}
			result--;
		}
		return result;
	}
	return 0;
}

// Each component is clamped to its own range. The current rounding mode selects the integer step.
// @retail 0x11f4f0
void real3_quantize_in_bounds(
	real const *in,
	real_bounds const *ranges,
	long bits,
	long *out)
{
	long i = 0;

	do
	{
		real value;
		real lo;
		real hi;

		if (ranges[i].lo > in[i])
		{
			value = ranges[i].lo;
		}
		else if (in[i] > ranges[i].hi)
		{
			value = ranges[i].hi;
		}
		else
		{
			value = in[i];
		}
		lo = ranges[i].lo;
		hi = ranges[i].hi;
		value = (value - lo) / ((hi - lo) / (real)((1 << bits) - 1));
		out[i] = real_to_long(value);
		i++;
	}
	while (i < 3);
}

// Each pair of bounds gives the exact values for zero and the largest code of the given bit width.
// @retail 0x11f580
void real3_dequantize_in_bounds(
	real const *ranges,
	long bits,
	real *out,
	long const *in)
{
	long i = 0;
	long maximum_code = (1 << bits) - 1;

	do
	{
		long code = in[i];
		real hi = ranges[i * 2 + 1];
		real lo = ranges[i * 2];
		real value;

		if (code == 0)
		{
			value = lo;
		}
		else if (code >= maximum_code)
		{
			value = hi;
		}
		else
		{
			value = ((real)(maximum_code - code) * lo + (real)code * hi) / (real)maximum_code;
		}
		out[i] = value;
		i++;
	}
	while (i < 3);
}

// The result includes the original box as well as the supplied points.
// @retail 0x11f5f0
void box2f_include_points(
	box2f *bounds,
	point2f const *points,
	long count)
{
	long i;

	for (i = 0; i < count; i++)
	{
		box2f_include_point(bounds, points + i);
	}
}
