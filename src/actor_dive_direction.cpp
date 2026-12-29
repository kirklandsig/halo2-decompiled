// @flags /O2 /arch:SSE /Gr
/* Chooses the side to which an actor dives out of the way of a hazard. */

#include "base_definitions.h"
#include "ai_actor.h"
#include "object_tag_definitions.h"
#include "path_sector_traces.h"
#include "vector_products.h"
#include "vector_magnitudes.h"
#include "actor_dive_direction.h"
#include "actor_behavior_formation.h"
#include "view_projection_and_weather.h"
#include "actor_path_maneuvers.h"

#define k_short_hazard_path_squared 0.0001f
#define k_minimum_heading_length 0.0001f
#define k_dive_heading_speed 1.0f
#define k_dive_clearance_advantage 0.3f

CHECK_OFFSET(s_unit_definition, unit.distance_of_dive_anim, 0x124);

/* Measures squared distance to the segment. A segment at most 0.01 units long counts as its start.
   The dot product and squared lengths sum terms in i, j, k order to match the original's code. */
PRIVATE __forceinline real point_segment_squared_distance(point3f const *point, point3f const *start, vector3f const *segment)
{
	real result;
	if (length_sq3f(segment) > k_short_hazard_path_squared)
	{
		vector3f offset;
		vector3d_from_points3d(start, point, &offset);
		real fraction = dot3f(&offset, segment) / length_sq3f(segment);
		vector3f separation;
		point_offset_along_vector(&offset.xyz, segment,
			-(fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction)), &separation.xyz);
		result = length_sq3f(&separation);
	}
	else
	{
		vector3f to_start;
		vector3d_from_points3d(point, start, &to_start);
		result = length_sq3f(&to_start);
	}
	return result;
}

// Normalizes the heading in place and returns its original length.
// A short heading stays unchanged and counts as zero.
// The sum starts with y * y to match the original's code.
PRIVATE __forceinline real vector2f_normalize_get_length(point2f *heading)
{
	real length = (real)sqrt(heading->y * heading->y + heading->x * heading->x);
	if (!(fabs(length) < k_minimum_heading_length))
	{
		real inverse_length = 1.0f / length;
		heading->x = inverse_length * heading->x;
		heading->y = inverse_length * heading->y;
		return length;
	}
	return 0.0f;
}

// The actor faces into danger and dives left or right relative to that heading.
// side gives the chosen side, either side, or NONE if neither is possible. is_over_drop stays false.
// distance is the distance the dive animation covers. A nonpositive distance leaves heading undefined.
// Returns true if the landing clears the hazard or has a decisive advantage over the other feasible landing.
// @retail 0x1a83e0
bool __stdcall actor_choose_dive_side(long actor_index, short *side, real *distance, point2f *heading, bool *is_over_drop)
{
	s_actor_view *actor = actor_get(actor_index);
	s_unit_definition *unit_tag = (s_unit_definition *)
		g_tag_instances[ai_object_get(actor->unit_index)->definition_index & k_tag_index_mask].bytes;
	bool clears_or_has_advantage = false;
	bool ends_over_drop = false;
	short dive_side = NONE;
	real dive_distance = unit_tag->unit.distance_of_dive_anim;
	point2f dive_heading;
	if (dive_distance > 0.0f)
	{
		// Face into the hazard's motion. For slow hazards use the bearing or the actor's own heading.
		dive_heading.x = -actor->hazard_velocity.i;
		dive_heading.y = -actor->hazard_velocity.j;
		if (vector2f_normalize_get_length(&dive_heading) < k_dive_heading_speed)
		{
			dive_heading.x = actor->hazard_position.x - actor->position.x;
			dive_heading.y = actor->hazard_position.y - actor->position.y;
			if (normalize2d(&dive_heading) == 0.0f)
			{
				dive_heading = actor->forward.xy;
				if (normalize2d(&dive_heading) == 0.0f)
					dive_heading = g_real_math_unit_i2d->xy;
			}
		}

		// Project both landing points perpendicular to the chosen heading.
		vector3f hazard_path;
		vector3d_from_points3d(&actor->hazard_position, &actor->predicted_hazard_position, &hazard_path);
		point3f left_end;
		point3f right_end;
		vector3f left_direction;
		vector3f right_direction;
		left_direction.i = 0.0f - dive_heading.y;
		left_direction.j = dive_heading.x;
		left_direction.k = 0.0f;
		right_direction.i = dive_heading.y;
		right_direction.j = 0.0f - dive_heading.x;
		right_direction.k = 0.0f;
		point_offset_along_vector(&actor->position, &left_direction, dive_distance, &left_end);
		point_offset_along_vector(&actor->position, &right_direction, dive_distance, &right_end);

		// Zero vertical distance restricts both dives to walkable sectors, so both drop flags stay false.
		// Measure each landing's clearance from the entire predicted hazard path.
		bool is_left_over_drop;
		bool is_right_over_drop;
		s_path_trace_result trace;
		bool can_dive_left = actor_can_evade_along_direction(actor_index, &left_direction.xy,
			dive_distance, 0.0f, &is_left_over_drop, &trace);
		real left_clearance = (real)sqrt(point_segment_squared_distance(&left_end, &actor->hazard_position, &hazard_path));
		bool is_left_clear = can_dive_left && left_clearance > actor->hazard_radius;
		bool can_dive_right = actor_can_evade_along_direction(actor_index, &right_direction.xy,
			dive_distance, 0.0f, &is_right_over_drop, &trace);
		real right_clearance = (real)sqrt(point_segment_squared_distance(&right_end, &actor->hazard_position, &hazard_path));
		bool is_right_clear = can_dive_right && right_clearance > actor->hazard_radius;

		// A clearance advantage over 0.3 units can win even if both landings are inside the hazard.
		// With no decisive advantage, either side will do and the return value reports clearance.
		if (can_dive_left)
		{
			if (can_dive_right)
			{
				real clearance_difference = left_clearance - right_clearance;
				if (is_left_over_drop > is_right_over_drop || is_left_clear > is_right_clear ||
					clearance_difference > k_dive_clearance_advantage)
				{
					dive_side = _evade_left;
					ends_over_drop = is_left_over_drop;
					clears_or_has_advantage = true;
				}
				else if (is_right_over_drop > is_left_over_drop || is_right_clear > is_left_clear ||
					clearance_difference < -k_dive_clearance_advantage)
				{
					dive_side = _evade_right;
					ends_over_drop = is_right_over_drop;
					clears_or_has_advantage = true;
				}
				else
				{
					dive_side = _evade_either_side;
					ends_over_drop = is_left_over_drop;
					clears_or_has_advantage = is_left_clear;
				}
			}
			else
			{
				dive_side = _evade_left;
				ends_over_drop = is_left_over_drop;
				clears_or_has_advantage = is_left_clear;
			}
		}
		else if (can_dive_right)
		{
			dive_side = _evade_right;
			ends_over_drop = is_right_over_drop;
			clears_or_has_advantage = is_right_clear;
		}
	}
	*side = dive_side;
	*distance = dive_distance;
	*is_over_drop = ends_over_drop;
	*heading = dive_heading;
	return clears_or_has_advantage;
}
