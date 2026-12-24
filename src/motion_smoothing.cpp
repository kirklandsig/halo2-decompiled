// @flags /O2 /Gr /arch:SSE
/* MOTION_SMOOTHING.CPP: motion smoothing and quantization helpers */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "vector_products.h"
#include "box_points.h"
#include <math.h>

real vector3f_normalize_get_length(vector3f *v);

// Moves a value toward a target within speed and acceleration limits; true once it is reached.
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
	real v0 = *velocity;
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

	real local_0 = time_step * time_step * acceleration_limit;
	limit = time_step * speed_limit;
	if (!(local_0 > limit))
		limit = local_0;

	if (limit >= (real)fabs(distance - v0 * time_step))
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
		/* the speed that stops within the distance at the acceleration limit (v * v = 2 * a * d), capped at the
		   speed limit; the product is written at both uses, with no named double local: one here makes this
		   function's LTCG callers keep 8-byte stack parity (a padded frame and register saves at entry, as noted
		   at vector3f_turn_with_acceleration below), and retail's first_person_user_animate_weapons shows
		   neither */
		real speed = fabs(distance) * acceleration_limit * 2.0f >= speed_limit_squared ? speed_limit :
			(real)sqrt(fabs(distance) * acceleration_limit * 2.0f);
		if (0.f > distance)
			speed = 0.f - speed;

		accel = (speed - v0) / time_step;
		if ((real)fabs(accel) > acceleration_limit)
		{
			long s = accel != 0.f ? (0.f > accel ? -1 : 1) : 0;
			accel = (real)s * acceleration_limit;
		}

		{
			real dv = accel * time_step;
			newv = dv + v0;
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

real arccosine_clamped(real cosine);

/* the position moved along a direction by a distance kept in double precision */
static __forceinline void vector3f_add_scaled_by_double(vector3f *position, vector3f const *direction, double distance)
{
	position->i = direction->i * distance + position->i;
	position->j = direction->j * distance + position->j;
	position->k = direction->k * distance + position->k;
}

// The parameters in the order retail's callers set them up (unit_update_aim_and_look loads the position after pushing
// the rate); the position step goes through a double-distance helper so that no double local pads
// this function's frame (a named double here makes its LTCG callers keep 8-byte stack parity).
// @retail 0x11f0d0
void vector3f_turn_with_acceleration(
	vector3f *forward,
	vector3f const *target,
	real rate,
	vector3f *position,
	real max_angle,
	real scale)
{
	vector3f axis;
	vector3f diff;
	real d;
	real angle;
	real step;
	real dist2;
	real theta;

	if (0.f >= scale && 0.f >= max_angle)
	{
		*position = *g_real_math_zero_vector3d;
		*forward = *target;
		return;
	}

	d = forward->i * target->i + (target->j * forward->j + target->k * forward->k);
	d = d < -1.f ? -1.f : d > 1.f ? 1.f : d;
	angle = arccosine_clamped(d);
	angle = angle * scale;
	angle = angle + angle;
	real limit = angle >= max_angle * max_angle ? max_angle : (real)sqrt(angle);

	cross3f(forward, target, &axis);
	vector3f_normalize_get_length(&axis);

	axis.i = axis.i * limit;
	axis.j = axis.j * limit;
	axis.k = axis.k * limit;
	diff.i = axis.i - position->i;
	diff.j = axis.j - position->j;
	diff.k = axis.k - position->k;
	dist2 = diff.k * diff.k + diff.j * diff.j + diff.i * diff.i;
	step = rate * scale;

	if (step * step * 5.f > dist2)
	{
		if (step > limit)
		{
			*position = *g_real_math_zero_vector3d;
			*forward = *target;
			return;
		}
		*position = axis;
	}
	else
	{
		vector3f_add_scaled_by_double(position, &diff, step / sqrt(dist2));
	}

	vector3f rotation_axis = *position;
	theta = vector3f_normalize_get_length(&rotation_axis) * rate;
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

// Packs a number between two bounds into a byte that never unpacks to more than the number.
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

// Packs three numbers, each within its own bounds, into integers of the given number of bits.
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

// Unpacks three integers of the given number of bits into numbers within their bounds.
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


// Widens a flat box until it holds all the given points.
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
