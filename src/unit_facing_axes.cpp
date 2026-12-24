// @flags /O2 /arch:SSE /Gr
/* Turns the facing of a walking unit to one of the four axes of its movement, so that it walks forward,
   backward or sideways. Used for players (player_align_facing_to_movement) and for actors on foot. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <math.h>

real vector3f_normalize_get_length(vector3f *v);
real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);

// Snaps direction, where the unit wants to face, to an axis of reference, its movement: 0 along it, 1
// against it, 2 to its left, 3 to its right. fallback is the unit's present forward vector. Without movement
// the axis is 0 and the result is direction itself, made level if not three_dimensional. result and
// axis_index may be NULL.
// @retail 0xe64e0
void unit_snap_facing_to_axis(vector3f const *reference, vector3f const *direction, vector3f const *fallback,
	bool three_dimensional, vector3f *result, short *axis_index)
{
	vector3f axes[4];
	bool valid = true;

	if (three_dimensional)
	{
		axes[0] = *reference;
		if (vector3f_normalize_get_length(&axes[0]) == 0.0f)
		{
			axes[0] = *fallback;
			valid = false;
		}
		/* In three dimensions there is no sideways axis: axes 2 and 3 are zero vectors. */
		axes[2] = *g_real_math_zero_vector3d;
	}
	else
	{
		axes[0] = *reference;
		axes[0].k = 0.0f;
		if (vector3f_normalize_get_length(&axes[0]) == 0.0f)
		{
			axes[0] = *fallback;
			valid = false;
		}
		axes[2].i = -axes[0].j;
		axes[2].j = axes[0].i;
		axes[2].k = 0.0f;
	}

	if (!valid)
	{
		if (axis_index)
			*axis_index = 0;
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
				vector3f_normalize_or_default(result, &axes[0]);
			}
		}
	}
	else
	{
		real fallback_dot;
		real direction_dot;
		real perpendicular_dot;

		for (long component = 0; component < 3; ++component)
			axes[1].n[component] = -axes[0].n[component];
		for (long component = 0; component < 3; ++component)
			axes[3].n[component] = -axes[2].n[component];
		if (three_dimensional)
		{
			fallback_dot = dot3f(fallback, &axes[0]);
			direction_dot = dot3f(direction, &axes[0]);
			perpendicular_dot = dot3f(direction, &axes[2]);
		}
		else
		{
			fallback_dot = fallback->i * axes[0].i + fallback->j * axes[0].j;
			direction_dot = direction->i * axes[0].i + direction->j * axes[0].j;
			perpendicular_dot = direction->i * axes[2].i + direction->j * axes[2].j;
		}

		/* The facing is sideways only if direction is nearly at right angles to the movement and not close to
		   straight up or down. The limit is wider while the unit itself is more than 60 degrees off the line
		   of the movement. */
		real up_dot = dot3f(g_real_math_up3d, direction);
		real threshold = 0.3f;

		if (fabs(fallback_dot) < 0.5f)
			threshold = 0.4f;

		bool along = fabs(direction_dot) > threshold;
		bool vertical = fabs(up_dot) > 0.9f;
		long index;

		if (along || vertical)
			index = direction_dot >= 0.0f ? 0 : 1;
		else
			index = perpendicular_dot >= 0.0f ? 2 : 3;

		if (axis_index)
			*axis_index = (short)index;
		if (result)
			*result = axes[index];
	}
}
