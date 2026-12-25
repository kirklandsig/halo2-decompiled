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
	real p0 = *position;
	real speed_limit_squared = speed_limit * speed_limit;
	real distance = target - p0;
	bool reached = false;
	real limit;
	real accel;
	real newv;
	real newp;

	if (wrap)
	{
		real half = (hi - lo) * 0.5f;
		if (distance > half)
			distance -= half * 2.f;
		else if (0.f - half > distance)
			distance = half * 2.f + distance;
	}

	// The smaller of the speed and acceleration limits on displacement sets the snap distance
	// on either side of the position predicted at the current velocity.
	real acceleration_margin = time_step * time_step * acceleration_limit;
	limit = time_step * speed_limit;
	if (!(acceleration_margin > limit))
		limit = acceleration_margin;

	if (limit >= (real)fabs(distance - initial_velocity * time_step))
	{
		newv = 0.f;
		newp = target;
		if (lo > newp)
			newp = lo;
		else if (newp > hi)
			newp = hi;
		reached = true;
	}
	else
	{
		/* Before the speed cap, the stopping speed satisfies v * v = 2 * acceleration * |distance|.
		   The product appears twice to match the original's code. */
		real speed = fabs(distance) * acceleration_limit * 2.0f >= speed_limit_squared ? speed_limit :
			(real)sqrt(fabs(distance) * acceleration_limit * 2.0f);
		if (0.f > distance)
			speed = 0.f - speed;

		accel = (speed - initial_velocity) / time_step;
		if ((real)fabs(accel) > acceleration_limit)
		{
			long s = accel != 0.f ? (0.f > accel ? -1 : 1) : 0;
			accel = (real)s * acceleration_limit;
		}

		{
			real dv = accel * time_step;
			newv = dv + initial_velocity;
			// The original adds half the velocity change to the new velocity for this step.
			newp = (dv * 0.5f + newv) * time_step + p0;
		}
		if (wrap)
		{
			if (lo > newp)
				newp = hi - lo + newp;
			else if (newp > hi)
				newp = newp - (hi - lo);
		}
		if (lo > newp)
			newp = lo;
		else if (newp > hi)
			newp = hi;
	}
	*velocity = newv;
	*position = newp;
	return reached;
}

/* This helper keeps the step length in double precision to match the original's code. */
static __forceinline void vector3f_add_scaled_by_double(vector3f *position, vector3f const *direction, double distance)
{
	position->i = direction->i * distance + position->i;
	position->j = direction->j * distance + position->j;
	position->k = direction->k * distance + position->k;
}

// The caller carries angular velocity from one tick to the next.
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
	vector3f axis;
	vector3f diff;
	real d;
	real angle;
	real step;
	real dist2;
	real theta;

	if (0.f >= acceleration_limit && 0.f >= speed_limit)
	{
		*angular_velocity = *g_real_math_zero_vector3d;
		*forward = *target;
		return;
	}

	d = forward->i * target->i + (target->j * forward->j + target->k * forward->k);
	d = d < -1.f ? -1.f : d > 1.f ? 1.f : d;
	angle = arccosine_clamped(d);
	angle = angle * acceleration_limit;
	angle = angle + angle;
	real limit = angle >= speed_limit * speed_limit ? speed_limit : (real)sqrt(angle);

	cross3f(forward, target, &axis);
	vector3f_normalize_get_length(&axis);

	axis.i = axis.i * limit;
	axis.j = axis.j * limit;
	axis.k = axis.k * limit;
	diff.i = axis.i - angular_velocity->i;
	diff.j = axis.j - angular_velocity->j;
	diff.k = axis.k - angular_velocity->k;
	dist2 = diff.k * diff.k + diff.j * diff.j + diff.i * diff.i;
	step = time_step * acceleration_limit;

	if (step * step * 5.f > dist2)
	{
		if (step > limit)
		{
			*angular_velocity = *g_real_math_zero_vector3d;
			*forward = *target;
			return;
		}
		*angular_velocity = axis;
	}
	else
	{
		vector3f_add_scaled_by_double(angular_velocity, &diff, step / sqrt(dist2));
	}

	vector3f rotation_axis = *angular_velocity;
	theta = vector3f_normalize_get_length(&rotation_axis) * time_step;
	if (theta != 0.f)
	{
		real s = (real)sin(theta);
		real c = (real)cos(theta);
		real dot = (forward->i * rotation_axis.i +
			(forward->j * rotation_axis.j + forward->k * rotation_axis.k)) * (1.f - c);
		real cx = forward->k * rotation_axis.i - forward->i * rotation_axis.k;
		real cy = forward->i * rotation_axis.j - forward->j * rotation_axis.i;
		real cz = forward->j * rotation_axis.k - forward->k * rotation_axis.j;
		forward->i = forward->i * c + rotation_axis.i * dot - cz * s;
		forward->j = forward->j * c + rotation_axis.j * dot - cx * s;
		forward->k = forward->k * c + rotation_axis.k * dot - cy * s;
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
			real v;
			if (result == 255)
				v = hi;
			else
				v = range * ((real)result * (1.f / 255.f)) + lo;
			if (!(v > value))
				break;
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
		real v;
		real lo;
		real hi;

		if (ranges[i].lo > in[i])
			v = ranges[i].lo;
		else if (in[i] > ranges[i].hi)
			v = ranges[i].hi;
		else
			v = in[i];
		lo = ranges[i].lo;
		hi = ranges[i].hi;
		v = (v - lo) / ((hi - lo) / (real)((1 << bits) - 1));
		out[i] = real_to_long(v);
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
	long max = (1 << bits) - 1;

	do
	{
		long q = in[i];
		real hi = ranges[i * 2 + 1];
		real lo = ranges[i * 2];
		real v;

		if (q == 0)
			v = lo;
		else if (q >= max)
			v = hi;
		else
			v = ((real)(max - q) * lo + (real)q * hi) / (real)max;
		out[i] = v;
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
