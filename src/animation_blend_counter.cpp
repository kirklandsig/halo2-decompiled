// @flags /O2 /Ob1 /arch:SSE /Gr
/* This counter times the blend between two animation poses in game ticks.
   Start at animation_blend_counter_set for the timing. animation_blend_get_weight turns
   the counter's position into a weight. animation_blend_node_orientations applies it
   to the rotations, translations and scales of the selected nodes. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_blend_counter.h"
#include "animation_state.h"
#include "x87_round.h"
#include "unit_animation_layers.h"
#include "value_limits.h"

CHECK_SIZE(s_blend_counter, sizeof(s_animation_blend_counter));

enum
{
	k_blend_tick_limit = 0x7f,
	k_animation_node_word_shift = 5,
	k_animation_node_bit_mask = 0x1f
};

/* Returns the fraction of the blend duration covered by progress_ticks.
   Written this way to match the original's code. */
#pragma optimize("p", on)
PRIVATE __forceinline real animation_blend_tick_fraction(real progress_ticks, real duration_ticks)
{
	return progress_ticks / duration_ticks;
}
#pragma optimize("", on)

// Sets the blend duration in seconds and counts up if counts_up is set, down otherwise.
// The counter rounds the duration to game ticks, limits it to 1 through 127 ticks and
// stores one tick less. One tick or less disables blending. A new blend starts one tick
// along. A change in duration or direction rescales the old progress. The same stored
// duration and direction leave the counter alone.
// @retail 0x1d9240
void animation_blend_counter_set(s_blend_counter *counter, char counts_up, real duration)
{
	long progress_after;
	long tick_count;
	long whole_ticks;

	duration = g_game_time_globals->ticks_per_second * duration;
	whole_ticks = real_to_long(duration);
	tick_count = whole_ticks;

	if (tick_count < 1)
		tick_count = 1;
	else if (tick_count > k_blend_tick_limit)
		tick_count = k_blend_tick_limit;
	tick_count--;

	if (tick_count > 0)
	{
		if (counter->duration_ticks)
		{
			long was_counting_up;

			if (counter->blend_flags & k_animation_blend_counts_up_flag)
				was_counting_up = 1;
			else
				was_counting_up = 0;
			if (counts_up == (char)was_counting_up && tick_count == counter->duration_ticks)
				return;
		}

		if (counter->duration_ticks)
		{
			// Multiply the old fraction by one less than the new stored duration.
			// This subtracts a second tick from the rounded, limited duration.
			// Drop the fractional part of the result.
			real denominator = (real)counter->duration_ticks;

			if (!(denominator > 1.0f))
				denominator = 1.0f;
			// The parameter takes the new progress, to match the original's code.
			duration = animation_blend_tick_fraction((real)counter->progress_ticks, denominator) * (real)(tick_count - 1);
			progress_after = real_truncate(duration);
		}
		else
			progress_after = counts_up ? 1 : tick_count - 1;

		counter->duration_ticks = (char)tick_count;
		counter->progress_ticks = (char)progress_after;
		counter->blend_flags = counts_up != 0; /* k_animation_blend_counts_up_flag */
	}
	else
	{
		counter->duration_ticks = 0;
		counter->progress_ticks = 0;
		counter->blend_flags = 0;
	}
}

// Advances the blend counter one tick and returns true even on the final tick.
// A disabled or finished counter returns false until another blend starts.
// @retail 0x1d9320
bool animation_blend_counter_advance(s_blend_counter *counter)
{
	bool result = false;

	if (counter->duration_ticks && !(counter->blend_flags & k_animation_blend_has_finished_flag))
	{
		if (counter->blend_flags & k_animation_blend_counts_up_flag)
		{
			counter->progress_ticks++;
			if (counter->progress_ticks >= counter->duration_ticks)
			{
				counter->blend_flags |= k_animation_blend_has_finished_flag;
				counter->progress_ticks = counter->duration_ticks;
			}
		}
		else
		{
			counter->progress_ticks--;
			if (counter->progress_ticks <= 0)
			{
				counter->blend_flags |= k_animation_blend_has_finished_flag;
				counter->progress_ticks = 0;
			}
		}
		result = true;
	}
	return result;
}

// @retail 0x1d9430
real animation_blend_seconds_remaining(s_blend_counter const *counter)
{
	long remaining_ticks = 0;
	real result = 0.0f;

	if (counter->duration_ticks)
	{
		if (counter->blend_flags & k_animation_blend_counts_up_flag)
		{
			remaining_ticks = counter->duration_ticks - counter->progress_ticks;
		}
		else
		{
			remaining_ticks = counter->progress_ticks;
		}
		result = (real)remaining_ticks * g_game_time_globals->seconds_per_tick;
	}
	return result;
}

// Returns the blend fraction eased in and out along a quintic curve.
// Keep the curve out of line when the original compiler builds the weight calculation.
__declspec(noinline) inline real animation_blend_quintic_curve(real fraction);

// Eases the blend fraction in and out along a quintic curve. Its slope and curvature vanish at both ends.
// @retail 0x1d9670
inline real animation_blend_quintic_curve(real fraction)
{
	real cube = fraction * fraction * fraction;
	real fourth_power = cube * fraction;
	real result = fourth_power * fraction * 6.0f - fourth_power * 15.0f + cube * 10.0f;

	return PIN(result, 0.0f, 1.0f);
}

// Returns the blend weight by applying the selected curve to the fraction of the counter's duration
// in progress_ticks. Unrecognized curves leave the blend linear.
// @retail 0x1d9370
real animation_blend_get_weight(s_blend_counter const *counter)
{
	real result = 0.0f;
	if (counter->duration_ticks)
	{
		real count = (real)counter->duration_ticks;

		if (!(count > 1.0f))
		{
			count = 1.0f;
		}
		result = (real)counter->progress_ticks / count;
		switch (counter->curve_type)
		{
		case _animation_blend_smoothstep:
			result = smoothstep(result);
			break;
		case _animation_blend_quintic:
			result = animation_blend_quintic_curve(result);
			break;
		case _animation_blend_quadratic_out:
			result -= 1.0f;
			result = 1.0f - result * result;
			break;
		case _animation_blend_cubic_out:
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

// The blend indexes the three translation components of s_animation_node_orientation.
struct s_blend_orientation
{
	real quaternion[k_animation_quaternion_component_count];
	real translation[3];
	real scale;
};
CHECK_SIZE(s_blend_orientation, sizeof(s_animation_node_orientation));

// Blend from the previous pose into the current one in place. A null mask includes every node.
// @retail 0x1d9470
void animation_blend_node_orientations(s_blend_counter const *counter, long node_count, dword const *node_mask,
	s_blend_orientation const *previous_orientations, s_blend_orientation *orientations)
{
	if (counter->duration_ticks)
	{
		real blend = animation_blend_get_weight(counter);
		short node_index;

		for (node_index = 0; node_index < node_count; previous_orientations++, orientations++, node_index++)
		{
			if (!node_mask ||
				(node_mask[node_index >> (long)k_animation_node_word_shift] & (1 << (node_index & k_animation_node_bit_mask))))
			{
				real first_product = orientations->quaternion[0] * previous_orientations->quaternion[0];
				real dot = first_product +
					previous_orientations->quaternion[1] * orientations->quaternion[1] +
					previous_orientations->quaternion[2] * orientations->quaternion[2] +
					orientations->quaternion[3] * previous_orientations->quaternion[3];
				real rotation_weight = blend;
				real previous_weight = 1.0f - blend;
				real length_squared;

				// Choose the quaternion sign that takes the shorter rotation.
				if (0.0f > dot)
				{
					rotation_weight = 0.0f - blend;
				}
				orientations->quaternion[0] = previous_orientations->quaternion[0] * previous_weight +
					orientations->quaternion[0] * rotation_weight;
				orientations->quaternion[1] = orientations->quaternion[1] * rotation_weight +
					previous_weight * previous_orientations->quaternion[1];
				orientations->quaternion[2] = orientations->quaternion[2] * rotation_weight +
					previous_weight * previous_orientations->quaternion[2];
				orientations->quaternion[3] = previous_orientations->quaternion[3] * previous_weight +
					orientations->quaternion[3] * rotation_weight;

				// Normalize the blended rotation, falling back to the identity at zero length.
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

				// Translation and scale always use the original blend weight.
				orientations->translation[0] =
					(orientations->translation[0] - previous_orientations->translation[0]) * blend + previous_orientations->translation[0];
				orientations->translation[1] =
					(orientations->translation[1] - previous_orientations->translation[1]) * blend + previous_orientations->translation[1];
				orientations->translation[2] =
					(orientations->translation[2] - previous_orientations->translation[2]) * blend + previous_orientations->translation[2];
				orientations->scale = (orientations->scale - previous_orientations->scale) * blend + previous_orientations->scale;
			}
		}
	}
}
