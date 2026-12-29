// @flags /O2 /arch:SSE /Gr
/* Rates how well one point can be seen from another. */

#include "collision_flags.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "ai_visibility_probes.h"
#include "collision_queries.h"
#include "structure_cluster_visibility.h"
#include "vector_magnitudes.h"
#include "vector_basis_and_quaternion.h"
#include "collision_result.h"

#define k_source_probe_spacing 0.25f
#define k_target_probe_spacing 0.1f
#define k_sight_short_line_distance 1.0f
#define k_sight_near_source_distance 1.0f
#define k_sight_near_target_distance 4.0f

// Rates the line of sight between two points as clear, partial or blocked.
// A side probe that disagrees with the center line gives partial sight. Blocked lines are classified
// by distance to the obstruction, skipping the near-target test with accepts_any_hit.
// @retail 0x1c8df0
short __stdcall ai_rate_line_of_sight(short source_cluster, point3f const *source, point3f const *target, short target_cluster,
	long ignore_object_index, long probe_mode, bool ignores_breakable_surfaces, bool ignores_vehicles,
	bool accepts_any_hit, long *blocker_index)
{
	short category;
	real hit_fraction;
	long hit_object_index = NONE;
	if (blocker_index)
		*blocker_index = NONE;

	// Skip all traces if the clusters (map regions) cannot see each other.
	if (source_cluster != NONE && target_cluster != NONE &&
		!(char)structure_cluster_can_see_cluster(source_cluster, target_cluster))
	{
		category = _sight_blocked;
		hit_fraction = 0.0f;
	}
	else
	{
		s_collision_test_result collision;
		collision.material_type = NONE;
		// accepts_any_hit stops at the first hit instead of finding the nearest one.
		long trace_flags = accepts_any_hit ? k_collision_ai_sight_any_hit_mask : k_collision_ai_sight_mask;
		if (ignores_breakable_surfaces)
			trace_flags |= k_collision_skip_breakable_flag;
		if (ignores_vehicles)
			trace_flags &= ~k_collision_vehicle_flag;

		// Save the center hit for distance classification and blocker reporting.
		bool is_center_clear;
		{
			vector3f direction;
			vector3d_from_points3d(source, target, &direction);
			if (!collision_trace_line(trace_flags, source, &direction, ignore_object_index, NONE, &collision))
				is_center_clear = true;
			else
			{
				is_center_clear = false;
				hit_fraction = collision.t;
				hit_object_index = collision.struck_object_index;
			}
		}

		if ((short)probe_mode != _sight_probe_center)
		{
			vector3f side;
			side.i = source->y - target->y;
			side.j = target->x - source->x;
			side.k = 0.0f;
			if (vector3f_normalize_get_length(&side) == 0.0f)
				side = *g_real_math_forward3d;

			trace_flags |= k_collision_any_hit_flag;
			bool probes_disagree;

			// From either side of the source, look for the opposite result.
			if ((short)probe_mode == _sight_probe_offset_source)
			{
				point3f left_point;
				point3f right_point;
				real const spacing = k_source_probe_spacing;
				left_point.x = source->x + side.i * spacing;
				left_point.y = source->y + side.j * spacing;
				left_point.z = source->z + side.k * spacing;
				right_point.x = source->x - side.i * spacing;
				right_point.y = source->y - side.j * spacing;
				right_point.z = source->z - side.k * spacing;
				if (is_center_clear)
				{
					probes_disagree = collision_trace_between_points(trace_flags, &left_point, target,
						ignore_object_index, NONE, &collision);
					if (!probes_disagree)
						probes_disagree = collision_trace_between_points(trace_flags, &right_point, target,
							ignore_object_index, NONE, &collision);
					if (probes_disagree)
					{
						hit_object_index = collision.struck_object_index;
						hit_fraction = collision.t;
					}
				}
				else
				{
					probes_disagree = !collision_trace_between_points(trace_flags, &left_point, target,
						ignore_object_index, NONE, &collision);
					if (!probes_disagree)
						probes_disagree = !collision_trace_between_points(trace_flags, &right_point, target,
							ignore_object_index, NONE, &collision);
				}
			}
			// Other modes probe from beside and below the target back toward the source.
			// A blocked center already settles the result.
			else if (is_center_clear)
			{
				point3f left_point;
				point3f right_point;
				point3f lower_point;
				left_point.x = target->x + side.i * k_target_probe_spacing;
				left_point.y = target->y + side.j * k_target_probe_spacing;
				left_point.z = target->z + side.k * k_target_probe_spacing;
				right_point.x = target->x - side.i * k_target_probe_spacing;
				right_point.y = target->y - side.j * k_target_probe_spacing;
				right_point.z = target->z - side.k * k_target_probe_spacing;
				lower_point.x = target->x + g_real_math_down3d->i * k_target_probe_spacing;
				lower_point.y = target->y + g_real_math_down3d->j * k_target_probe_spacing;
				lower_point.z = target->z + g_real_math_down3d->k * k_target_probe_spacing;
				probes_disagree = collision_trace_between_points(trace_flags, &left_point, source,
					ignore_object_index, NONE, &collision);
				if (!probes_disagree)
					probes_disagree = collision_trace_between_points(trace_flags, &right_point, source,
						ignore_object_index, NONE, &collision);
				if (!probes_disagree)
					probes_disagree = collision_trace_between_points(trace_flags, &lower_point, source,
						ignore_object_index, NONE, &collision);
				if (probes_disagree)
				{
					hit_object_index = collision.struck_object_index;
					hit_fraction = collision.t;
				}
			}
			else
				probes_disagree = false;
			if (probes_disagree)
			{
				category = _sight_partial;
				goto finish;
			}
		}

		// On short lines a hit blocks the whole view. Otherwise test the source first.
		if (is_center_clear)
			category = _sight_clear;
		else
		{
			vector3f offset;
			vector3d_from_points3d(source, target, &offset);
			real distance = magnitude3d(&offset);
			if (distance < k_sight_short_line_distance)
				category = _sight_blocked;
			else if (distance * hit_fraction < k_sight_near_source_distance)
				category = _sight_blocked_near_source;
			else if (!accepts_any_hit && (1.0f - hit_fraction) * distance < k_sight_near_target_distance)
				category = _sight_blocked_near_target;
			else
				category = _sight_blocked;
		}
	}

finish:
	// Report the object that was hit if less than 4 units of the line remain beyond the hit.
	// The line ends at the target, but a reversed probe ends at the source. The saved fraction
	// always scales the length of the center line. Report a blocker only if the center trace
	// requested the nearest hit. A side probe can supply the blocker even though it accepts any hit.
	if (blocker_index && !accepts_any_hit && category >= _sight_partial)
	{
		vector3f line;
		vector3d_from_points3d(source, target, &line);
		if ((1.0f - hit_fraction) * magnitude3d(&line) < k_sight_near_target_distance)
			*blocker_index = hit_object_index;
	}
	return category;
}
