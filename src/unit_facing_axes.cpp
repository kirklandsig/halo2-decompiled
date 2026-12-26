// @flags /O2 /arch:SSE /Gr
/* Turns the facing of a walking unit to one of the four axes of its movement, so that it walks forward,
   backward or sideways. Used for players (player_align_facing_to_movement) and for actors on foot. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_script_values.h"
#include "unit_facing_axes.h"
#include "render_light_setup.h"
#include "polygon_clip_and_projection.h"

/* These axes describe facing relative to travel. Facing left of the path means walking
   right relative to the body, so _facing_axis_left has the value of _movement_axis_right. */
enum
{
	_facing_axis_forward = 0,
	_facing_axis_backward = 1,
	_facing_axis_left = 2,
	_facing_axis_right = 3,
	k_facing_axis_count = 4
};

#define k_sideways_aim_limit 0.3f
#define k_hold_sideways_aim_limit 0.4f
#define k_sideways_facing_limit 0.5f
#define k_vertical_aim_threshold 0.9f

// Snaps direction to a movement axis of reference (0 forward, 1 back, 2 left, 3 right).
// Without usable movement, axis 0 keeps direction in 3D. In planar mode it uses the normalized
// horizontal direction or the current facing (fallback) if that fails. Either output may be null.
// @retail 0xe64e0
void unit_snap_facing_to_axis(vector3f const *reference, vector3f const *direction, vector3f const *fallback,
	bool three_dimensional, vector3f *result, short *axis_index)
{
	vector3f axes[k_facing_axis_count];
	bool has_movement = true;

	// Use the whole movement vector in 3D and only its horizontal part on the ground.
	if (three_dimensional)
	{
		axes[_facing_axis_forward] = *reference;
		if (vector3f_normalize_get_length(&axes[_facing_axis_forward]) == 0.0f)
		{
			axes[_facing_axis_forward] = *fallback;
			has_movement = false;
		}
		/* In three dimensions both sideways axes are zero, so a sideways choice returns axis 2
		   and a zero vector. */
		axes[_facing_axis_left] = *g_real_math_zero_vector3d;
	}
	else
	{
		axes[_facing_axis_forward] = *reference;
		axes[_facing_axis_forward].k = 0.0f;
		if (vector3f_normalize_get_length(&axes[_facing_axis_forward]) == 0.0f)
		{
			axes[_facing_axis_forward] = *fallback;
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
				*result = *direction;
			}
			else
			{
				*result = *direction;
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
			facing_forward_dot = dot3f(fallback, &axes[_facing_axis_forward]);
			aim_forward_dot = dot3f(direction, &axes[_facing_axis_forward]);
			aim_left_dot = dot3f(direction, &axes[_facing_axis_left]);
		}
		else
		{
			facing_forward_dot = fallback->i * axes[_facing_axis_forward].i + fallback->j * axes[_facing_axis_forward].j;
			aim_forward_dot = direction->i * axes[_facing_axis_forward].i + direction->j * axes[_facing_axis_forward].j;
			aim_left_dot = direction->i * axes[_facing_axis_left].i + direction->j * axes[_facing_axis_left].j;
		}

		/* A sideways choice requires nearly perpendicular aim away from the vertical.
		   The range widens when the current facing is more than 60 degrees from
		   both forward and backward along the movement axis. */
		real up_dot = dot3f(g_real_math_up3d, direction);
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
