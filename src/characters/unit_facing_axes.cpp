// @flags /O2 /arch:SSE /Gr
/* Turns the facing of a walking unit to one of the four axes of its movement, so that it walks forward,
   backward or sideways. Used for players (player_align_facing_to_movement) and for actors on foot. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_script_values.h"
#include "unit_facing_axes.h"
#include "vector_magnitudes.h"

#define k_sideways_aim_limit 0.3f
#define k_hold_sideways_aim_limit 0.4f
#define k_sideways_facing_limit 0.5f
#define k_vertical_aim_threshold 0.9f

// Turns the facing of a unit to the axis of its movement that suits its aim. Writes the direction to result and
// the _facing_axis_ value to axis_index. Either output may be null.
// Without usable movement the axis is _facing_axis_forward and result is the aim. On the ground the result is
// the normalized horizontal aim, or the current facing if the horizontal aim is too short to normalize.
// @retail 0xe64e0
void unit_snap_facing_to_axis(vector3f const *movement, vector3f const *aim, vector3f const *current_facing,
	bool three_dimensional, vector3f *result, short *axis_index)
{
	vector3f axes[k_facing_axis_count];
	bool has_movement = true;

	// Use the whole movement vector in 3D and only its horizontal part on the ground.
	if (three_dimensional)
	{
		axes[_facing_axis_forward] = *movement;
		if (vector3f_normalize_get_length(&axes[_facing_axis_forward]) == 0.0f)
		{
			axes[_facing_axis_forward] = *current_facing;
			has_movement = false;
		}
		/* In three dimensions both sideways axes are zero, so a sideways choice returns
		   _facing_axis_left and a zero vector. */
		axes[_facing_axis_left] = *g_real_math_zero_vector3d;
	}
	else
	{
		axes[_facing_axis_forward] = *movement;
		axes[_facing_axis_forward].k = 0.0f;
		if (vector3f_normalize_get_length(&axes[_facing_axis_forward]) == 0.0f)
		{
			axes[_facing_axis_forward] = *current_facing;
			has_movement = false;
		}
		axes[_facing_axis_left].i = -axes[_facing_axis_forward].j;
		axes[_facing_axis_left].j = axes[_facing_axis_forward].i;
		axes[_facing_axis_left].k = 0.0f;
	}

	// Without movement, keep the aim. A vertical aim on the ground needs the old facing.
	if (!has_movement)
	{
		if (axis_index)
			*axis_index = _facing_axis_forward;
		if (result)
		{
			if (three_dimensional)
			{
				*result = *aim;
			}
			else
			{
				*result = *aim;
				result->k = 0.0f;
				vector3f_normalize_or_default(result, &axes[_facing_axis_forward]);
			}
		}
	}
	else
	{
		real facing_forward_dot;
		real aim_forward_dot;
		real aim_left_dot;

		// Complete the opposite axes and project the aim and current facing.
		for (long component = 0; component < (long)NUMBEROF(axes[_facing_axis_forward].n); ++component)
			axes[_facing_axis_backward].n[component] = -axes[_facing_axis_forward].n[component];
		for (long component = 0; component < (long)NUMBEROF(axes[_facing_axis_forward].n); ++component)
			axes[_facing_axis_right].n[component] = -axes[_facing_axis_left].n[component];

		if (three_dimensional)
		{
			facing_forward_dot = dot3f(current_facing, &axes[_facing_axis_forward]);
			aim_forward_dot = dot3f(aim, &axes[_facing_axis_forward]);
			aim_left_dot = dot3f(aim, &axes[_facing_axis_left]);
		}
		else
		{
			facing_forward_dot = current_facing->i * axes[_facing_axis_forward].i + current_facing->j * axes[_facing_axis_forward].j;
			aim_forward_dot = aim->i * axes[_facing_axis_forward].i + aim->j * axes[_facing_axis_forward].j;
			aim_left_dot = aim->i * axes[_facing_axis_left].i + aim->j * axes[_facing_axis_left].j;
		}

		/* A sideways choice requires nearly perpendicular aim away from the vertical.
		   The range widens when the current facing is more than 60 degrees from
		   both forward and backward along the movement axis. */
		real up_dot = dot3f(g_real_math_up3d, aim);
		real threshold = k_sideways_aim_limit;

		if (fabs(facing_forward_dot) < k_sideways_facing_limit)
			threshold = k_hold_sideways_aim_limit;

		bool along = fabs(aim_forward_dot) > threshold;
		bool vertical = fabs(up_dot) > k_vertical_aim_threshold;
		long index;

		if (along || vertical)
			index = aim_forward_dot >= 0.0f ? _facing_axis_forward : _facing_axis_backward;
		else
			index = aim_left_dot >= 0.0f ? _facing_axis_left : _facing_axis_right;

		if (axis_index)
			*axis_index = (short)index;
		if (result)
			*result = axes[index];
	}
}
