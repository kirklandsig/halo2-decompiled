// @flags /O2 /Ob1 /arch:SSE /Gr
/* The counter that times the blend from one animation pose to the next: it runs for a number of game ticks,
   and its position gives the weight with which the nodes of two poses are mixed. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_blend_counter.h"
#include "x87_round.h"
#include "unit_animation_layers.h"

/* Each tick moves progress_ticks by one toward duration_ticks or zero. Bit 0 of blend_flags selects the upward direction and
   bit 1 marks completion. A zero count disables blending. The curve_type field determines how
   animation_blend_get_weight converts the counter position to a weight. */
struct s_blend_counter
{
	char progress_ticks;
	char duration_ticks;
	char curve_type;
	byte blend_flags;
};

/* Written this way to match the original's code. */
#pragma optimize("p", on)
PRIVATE __forceinline real animation_blend_tick_fraction(real value, real count)
{
 return value / count;
}
#pragma optimize("", on)

// Starts a blend of x seconds, upward if flag is set. The count is one less than the duration in ticks,
// capped at 126. One tick or less disables blending. An unchanged direction and count preserve progress.
// Otherwise an existing blend scales its old fraction by the new count minus one and truncates it.
// @retail 0x1d9240
void animation_blend_counter_set(s_blend_counter *p, char flag, real x)
{
	long value;
	long n;
	long q;

	x = g_game_time_globals->ticks_per_second * x;
	q = real_to_long(x);
	n = q;

	if (n < 1)
		n = 1;
	else if (n > 0x7f)
		n = 0x7f;
	n--;

	if (n > 0)
	{
		if (p->duration_ticks)
		{
			long forward;

			if (p->blend_flags & 1)
				forward = 1;
			else
				forward = 0;
			if (flag == (char)forward && n == p->duration_ticks)
				return;
		}

		if (p->duration_ticks)
		{
			real denominator = (real)p->duration_ticks;

			if (!(denominator > 1.0f))
				denominator = 1.0f;
			x = animation_blend_tick_fraction((real)p->progress_ticks, denominator) * (real)(n - 1);
			value = real_truncate(x);
		}
		else
			value = flag ? 1 : n - 1;

		p->duration_ticks = (char)n;
		p->progress_ticks = (char)value;
		p->blend_flags = flag != 0;
	}
	else
	{
		p->duration_ticks = 0;
		p->progress_ticks = 0;
		p->blend_flags = 0;
	}
}

/* Moves the counter one tick toward its end; false if there is no blend or it has finished before. */
// @retail 0x1d9320
bool animation_blend_counter_advance(s_blend_counter *p)
{
	bool result = false;

	if (p->duration_ticks && !(p->blend_flags & 2))
	{
		if (p->blend_flags & 1)
		{
			p->progress_ticks++;
			if (p->progress_ticks >= p->duration_ticks)
			{
				p->blend_flags |= 2;
				p->progress_ticks = p->duration_ticks;
			}
		}
		else
		{
			p->progress_ticks--;
			if (p->progress_ticks <= 0)
			{
				p->blend_flags |= 2;
				p->progress_ticks = 0;
			}
		}
		result = true;
	}
	return result;
}

// @retail 0x1d9430
real animation_blend_seconds_remaining(s_blend_counter const *p)
{
	long remaining_ticks = 0;
	real result = 0.0f;

	if (p->duration_ticks)
	{
		if (p->blend_flags & 1)
		{
			remaining_ticks = p->duration_ticks - p->progress_ticks;
		}
		else
		{
			remaining_ticks = p->progress_ticks;
		}
		result = (real)remaining_ticks * g_game_time_globals->seconds_per_tick;
	}
	return result;
}

#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

__declspec(noinline) inline real animation_blend_quintic_curve(real t);

// Eases t in and out: 6t^5 - 15t^4 + 10t^3, clamped to [0, 1].
// @retail 0x1d9670
inline real animation_blend_quintic_curve(real t)
{
	real t3 = t * t * t;
	real t4 = t3 * t;
	real result = t4 * t * 6.0f - t4 * 15.0f + t3 * 10.0f;

	return PIN(result, 0.0f, 1.0f);
}

/* The weight of the blend: value / count shaped by curve_type and clamped to [0, 1]. The types 1 and 2 ease
   in and out (cubic and quintic), 3 and 4 only out (quadratic and cubic); any other is linear. */
// @retail 0x1d9370
real animation_blend_get_weight(s_blend_counter const *p)
{
	real result = 0.0f;
	if (p->duration_ticks)
	{
		real count = (real)p->duration_ticks;

		if (!(count > 1.0f))
		{
			count = 1.0f;
		}
		result = (real)p->progress_ticks / count;
		switch (p->curve_type)
		{
		case 1:
			result = smoothstep(result);
			break;
		case 2:
			result = animation_blend_quintic_curve(result);
			break;
		case 3:
			result -= 1.0f;
			result = 1.0f - result * result;
			break;
		case 4:
		{
			result = 1.0f - (1.0f - result) * (1.0f - result) * (1.0f - result);
			break;
		}
		}
		if (0.0f > result)
			result = 0.0f;
		else if (result > 1.0f)
			result = 1.0f;
	}
	return result;
}

struct s_blend_orientation
{
	real quaternion[4];
	real translation[3];
	real scale;
};

/* Blends the nodes in the mask, or all of them without one, from previous_orientations toward orientations by the counter's
   weight. The result replaces orientations, with its quaternions normalized again. */
// @retail 0x1d9470
void animation_blend_node_orientations(s_blend_counter const *p, long count, dword const *mask, s_blend_orientation const *previous_orientations, s_blend_orientation *orientations)
{
	if (p->duration_ticks)
	{
		real t = animation_blend_get_weight(p);
		short i;

		for (i = 0; i < count; previous_orientations++, orientations++, i++)
		{
			if (!mask || (mask[i >> 5] & (1 << (i & 0x1f))))
			{
				real first_product = orientations->quaternion[0] * previous_orientations->quaternion[0];
				real dot = first_product +
					previous_orientations->quaternion[1] * orientations->quaternion[1] +
					previous_orientations->quaternion[2] * orientations->quaternion[2] +
					orientations->quaternion[3] * previous_orientations->quaternion[3];
				real weight = t;
				real previous_weight = 1.0f - t;
				real length_squared;

				if (0.0f > dot)
				{
					weight = 0.0f - t;
				}
				orientations->quaternion[0] = previous_orientations->quaternion[0] * previous_weight + orientations->quaternion[0] * weight;
				orientations->quaternion[1] = orientations->quaternion[1] * weight + previous_weight * previous_orientations->quaternion[1];
				orientations->quaternion[2] = orientations->quaternion[2] * weight + previous_weight * previous_orientations->quaternion[2];
				orientations->quaternion[3] = previous_orientations->quaternion[3] * previous_weight + orientations->quaternion[3] * weight;
				length_squared = orientations->quaternion[0] * orientations->quaternion[0] +
					orientations->quaternion[1] * orientations->quaternion[1] +
					orientations->quaternion[2] * orientations->quaternion[2] +
					orientations->quaternion[3] * orientations->quaternion[3];
				if (length_squared > 0.0f)
				{
					real inverse = (real)(1.0f / sqrt(length_squared));

					orientations->quaternion[0] *= inverse;
					orientations->quaternion[1] *= inverse;
					orientations->quaternion[2] *= inverse;
					orientations->quaternion[3] *= inverse;
				}
				else
				{
					real zero = 0.0f;
					orientations->quaternion[0] = zero;
					orientations->quaternion[1] = zero;
					orientations->quaternion[2] = zero;
					orientations->quaternion[3] = zero + 1.0f;
				}
				orientations->translation[0] = (orientations->translation[0] - previous_orientations->translation[0]) * t + previous_orientations->translation[0];
				orientations->translation[1] = (orientations->translation[1] - previous_orientations->translation[1]) * t + previous_orientations->translation[1];
				orientations->translation[2] = (orientations->translation[2] - previous_orientations->translation[2]) * t + previous_orientations->translation[2];
				orientations->scale = (orientations->scale - previous_orientations->scale) * t + previous_orientations->scale;
			}
		}
	}
}
