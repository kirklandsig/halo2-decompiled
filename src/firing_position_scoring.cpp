// @flags /O2 /arch:SSE /Gr
/* Scores the firing positions an actor can choose. Start at firing_position_score_candidates
   and firing_position_finalize_candidate near the end. Each table selects rules by search type.
   A flagged position ranks behind an unflagged one of equal validity.
   The first table scores or flags candidates before sorting. The second uses the visibility rating and tests
   flight access one candidate at a time in rank order. With no candidate, its rules tell the search whether
   it can stop early and how many points a candidate can still earn.
   The request and context share storage. Casts to the request read the full 16-bit search type
   or the target points. The context exposes only the low byte of the type.
   Weapon and style accessors return untyped pointers to the character settings and AI style.
   firing_position_hash_owner_key and firing_position_is_same_key serve the separate table
   that records which actor owns each position. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "firing_position_scoring.h"
#include "firing_position_selection.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "unit_accessors.h"
#include "unit_weapon_views.h"
#include "actor_shared_records.h"
#include "normalize3d.h"
#include "x87_round.h"
#include "structure_cluster_visibility.h"
#include "path_node_bindings.h"
#include "path_sector_traces.h"
#include "character_tag_accessors.h"
#include "actor_behavior_target_search.h"
#include "actor_styles.h"
#include "actor_threat_assessment.h"
#include "actor_behavior_follow_leader.h"
#include "scenario_squads.h"
#include "squads.h"
#include "vector_magnitudes.h"
#include "firing_position_geometry.h"
#include "pathfinding_surfaces.h"
#include "quaternion_and_segment_math.h"
#include "simulation_entity_create.h"
#include "flight_path_reachability.h"
#include "actor_unit_management.h"
#include "structure_point_cluster.h"
#include "ai_visibility_probes.h"
#include "view_projection_and_weather.h"
#include "value_limits.h"

enum
{
	k_pathfinding_edge_none = 0xffff,
	k_owner_hash_byte_mask = 0xff,
	k_owner_hash_shift = 2,
	k_search_visible_count = 7,
	k_search_seen_count_limit = 4,
	// Eleven rules and a zero-filled entry that ends the walk.
	k_firing_position_pre_evaluator_count = 12
};

enum e_firing_position_search_type
{
	_firing_position_search_combat = 0,
	_firing_position_search_retreat = 1,
	_firing_position_search_cover = 2,
	_firing_position_search_inspection = 3,
	_firing_position_search_squad_area = 4,
	_firing_position_search_avoid_hazard = 6,
	_firing_position_search_reposition = 7,
	_firing_position_search_after_search = 8
};

enum e_firing_position_search_flags
{
	k_firing_position_search_all_mask = -1,
	k_firing_position_search_combat_flag = 1 << _firing_position_search_combat,
	k_firing_position_search_retreat_flag = 1 << _firing_position_search_retreat,
	k_firing_position_search_cover_flag = 1 << _firing_position_search_cover,
	k_firing_position_search_inspection_flag = 1 << _firing_position_search_inspection,
	k_firing_position_search_squad_area_flag = 1 << _firing_position_search_squad_area,
	k_firing_position_search_target_or_leader_flag = 1 << _firing_position_search_target_or_leader,
	k_firing_position_search_avoid_hazard_flag = 1 << _firing_position_search_avoid_hazard,
	k_firing_position_search_reposition_flag = 1 << _firing_position_search_reposition,
	k_firing_position_search_after_search_flag = 1 << _firing_position_search_after_search
};

enum e_cover_side
{
	_cover_side_none = 0,
	_cover_side_right = 1,
	_cover_side_left = 2,
	_cover_side_center = 3
};

enum e_firing_line_proximity
{
	_firing_line_clear = 0,
	_firing_line_near = 1,
	_firing_line_direct = 2
};

enum e_weapon_range_override
{
	_weapon_range_first_override = 1,
	_weapon_range_second_override = 2
};

enum e_aim_origin_mode
{
	_aim_origin_standing = 1,
	_aim_origin_crouching = 2,
	_aim_origin_weapon_offset = 3
};

#define k_firing_position_cluster_lookup_flag 8
#define k_pathfinding_edge_cover_flag 8 // Bit 3 of the high byte of the edge flags.
#define k_character_movement_stay_near_allies_flag 4

#define k_real_epsilon 0.0001f
#define k_real_maximum 3.4028235e38f
#define k_cosine_45_degrees 0.70710677f
#define k_cosine_30_degrees 0.8660254f
#define k_forward_cone_bonus_scale 7.464101f
#define k_sqrt_two 1.4142135f
#define k_forward_scoring_distance_squared 900.f
#define k_forward_moving_speed_squared 6.25f
#define k_forward_flag_distance_squared 64.f
#define k_target_proximity_distance_reciprocal 0.05f
#define k_clearance_line_distance_squared 12.25f
#define k_ally_proximity_falloff_reciprocal 0.083333336f
#define k_search_visibility_approach_distance 6.f
#define k_search_unseen_seconds 10.f
#define k_sight_near_source_distance 1.f
#define k_hazard_bonus_margin 2.5f
#define k_hazard_bonus_per_unit 8.f
#define k_hazard_maximum_bonus 20.f
#define k_hazard_approach_distance 3.f
#define k_cover_trace_distance 0.35f
#define k_cover_peek_setback 0.15f
#define k_cover_peek_side_offset 0.25f
#define k_center_cover_aim_drop 0.1f
#define k_inspection_falloff_distance 20.f
#define k_inspection_minimum_gain 7.5f
#define k_search_target_distance_limit 20.f
#define k_threat_full_clearance_fraction 0.8f
#define k_weapon_full_range_fraction 0.8f
#define k_preferred_range_margin 2.f
#define k_ally_full_bonus_distance 3.f
#define k_ally_proximity_limit 15.f
#define k_preferred_usage_bonus 4.f
#define k_preferred_on_foot_area_bonus 4.f
#define k_default_forward_score_scale 5.f
#define k_preferred_position_bonus 10.f
#define k_usable_cover_bonus 4.f
#define k_exclusion_sphere_bonus 10.f
#define k_inspection_range_bonus 20.f
#define k_search_approach_bonus 5.f
#define k_search_target_bonus_per_unit 0.25f
#define k_area_approach_bonus 8.f
#define k_target_proximity_bonus 8.f
#define k_threat_clearance_bonus 8.f
#define k_search_direction_weight 15.f
#define k_reposition_travel_bonus 8.f
#define k_reposition_distance_bonus 10.f
#define k_weapon_range_bonus 10.f
#define k_preferred_range_bonus 10.f
#define k_matching_binding_bonus 20.f
#define k_clearance_line_bonus 6.f
#define k_clearance_line_bonus_per_unit 0.25f
#define k_squad_approach_maximum_weight 12.f
#define k_squad_approach_range_scale 1.5f
#define k_near_player_line_bonus 1.5f
#define k_direct_ally_line_bonus 4.f
#define k_near_ally_line_bonus 6.5f
#define k_clear_firing_line_bonus 10.f
#define k_near_ally_rear_line_bonus 3.f
#define k_clear_ally_rear_line_bonus 6.f
#define k_squad_approach_minimum_weight 4.f
#define k_leader_proximity_bonus 12.f
#define k_flight_access_bonus 15.f
#define k_ally_proximity_bonus 10.f
#define k_search_unseen_bonus 15.f
#define k_search_bonus_per_missing_sighting 5.f
#define k_perch_blocked_near_target_bonus 8.f
#define k_exposed_perch_bonus 6.f
#define k_blocked_perch_bonus 12.f
#define k_concealment_near_source_bonus 12.f
#define k_concealment_blocked_bonus 10.f
#define k_concealment_maximum_bonus 15.f
#define k_concealment_near_target_bonus 4.f
#define k_reposition_obscured_view_bonus 2.f
#define k_inspection_partial_view_bonus 10.f
#define k_optional_partial_view_bonus 2.5f
#define k_combat_partial_view_bonus 5.f
#define k_reposition_clear_view_bonus 10.f
#define k_inspection_clear_view_bonus 20.f
#define k_combat_clear_view_bonus 15.f
#define k_optional_clear_view_bonus 6.f

typedef void (__stdcall *firing_position_pre_evaluate_proc)(
	long, s_firing_position_search_context *, short, s_firing_position_candidate *);

/* A rule for all candidates. flags selects the search types that use the rule. */
struct firing_position_pre_evaluator
{
	short flags;
	firing_position_pre_evaluate_proc proc;
};

s_firing_position_candidate *g_firing_position_candidate_table;
extern firing_position_pre_evaluator g_firing_position_pre_evaluator_table[k_firing_position_pre_evaluator_count];

CHECK_OFFSET(s_character_definition, movement_settings, 0x5c);

// Dynamic positions use the world transform of a cover marker.
CHECK_SIZE(s_object_marker, 0x70);
CHECK_OFFSET(s_object_marker, matrix.up, 0x54);
CHECK_OFFSET(s_object_marker, matrix.position, 0x60);

// Hashes a reference for g_firing_position_owners: four times its low byte, which fits the 0x400 buckets.
// @retail 0x25dd20
long __stdcall firing_position_hash_owner_key(long key)
{
	return (key & k_owner_hash_byte_mask) << k_owner_hash_shift;
}

// Tests whether two owner keys refer to the same firing position.
// @retail 0x25dd30
bool __stdcall firing_position_is_same_key(long first_key, long second_key)
{
	return first_key == second_key;
}

// Applies the scoring rules common to all firing position searches. Flags remembered positions and,
// when checking hazards, unsafe positions and approaches. Rewards clearance from spheres, preferred
// flags and positions, areas favored on foot and, when requested, a forward bearing.
// @retail 0x25dd50
void __stdcall firing_position_apply_common_scores(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	s_actor_view *actor = actor_get(actor_index);

	for (short position_index = 0; position_index < count; position_index++)
	{
		s_firing_position_candidate *position = &positions[position_index];

		if (!position->is_valid)
		{
			continue;
		}

		// Skip recent positions unless this search can reconsider flagged candidates.
		if (firing_position_is_in_history(actor_index, position->reference))
		{
			position->is_flagged = true;
			if (!context->allows_flagged_positions)
			{
				position->is_valid = false;
				continue;
			}
		}

		// Score clearance from the current hazard and flag positions inside it or with unsafe approaches.
		if (context->checks_hazard_clearance)
		{
			vector3f segment;
			vector3f offset;
			real reach;

			vector3d_from_points3d(&actor->hazard_position, &actor->predicted_hazard_position, &segment);
			vector3d_from_points3d(&actor->hazard_midpoint, &position->position, &offset);
			reach = actor->hazard_bounds_radius + k_hazard_bonus_margin;

			// Only candidates near the predicted path can earn the clearance bonus.
			if (length_sq3f(&offset) < reach * reach)
			{
				real hazard_distance;

				if ((real)sqrt(length_sq3f(&segment)) > 0.f)
				{
					hazard_distance = point_to_segment_distance_squared(&position->position, &actor->hazard_position, &segment);
				}
				else
				{
					vector3f delta;

					vector3d_from_points3d(&position->position, &actor->hazard_position, &delta);
					// The original compares plain distance with squared radii for a stationary hazard.
					hazard_distance = (real)sqrt(length_sq3f(&delta));
				}

				// Flag positions inside the hazard. Just outside, the bonus rises to 20.
				real bonus = 0.f;
				if (actor->hazard_radius * actor->hazard_radius > hazard_distance)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
						continue;
					}
				}
				else if ((actor->hazard_radius + k_hazard_bonus_margin) *
					(actor->hazard_radius + k_hazard_bonus_margin) > hazard_distance)
				{
					bonus = ((real)sqrt(hazard_distance) - actor->hazard_radius) * k_hazard_bonus_per_unit;
				}
				else
				{
					bonus = k_hazard_maximum_bonus;
				}
				position->score += bonus;
			}

			// If the actor is nearby but clear, flag an initial 3-unit move into the hazard's path.
			reach = actor->hazard_bounds_radius + k_hazard_approach_distance;
			if (reach * reach > actor->hazard_midpoint_distance_squared && actor->hazard_distance > actor->hazard_radius)
			{
				real radius = actor->hazard_radius;

				if (point_to_segment_distance_squared(&actor->position, &actor->hazard_position, &segment) > radius * radius)
				{
					vector3f movement;

					vector3f_scale(&position->initial_travel_direction, k_hazard_approach_distance, &movement);
					if (length_sq3f(&movement) > k_real_epsilon)
					{
						real movement_radius = actor->hazard_radius;

						if (segment_to_segment_distance_squared(&actor->position, &movement, &actor->hazard_position, &segment) <
							movement_radius * movement_radius)
						{
							position->is_flagged = true;
							if (!context->allows_flagged_positions)
							{
								position->is_valid = false;
								continue;
							}
						}
					}
				}
			}
		}

		// Use the smallest fraction of a sphere radius, capped at one.
		if (context->sphere_count > 0)
		{
			real nearest_ratio_squared = 1.f;

			for (short j = 0; j < context->sphere_count; j++)
			{
				real ratio_squared = k_real_maximum;
				vector3f delta;

				vector3d_from_points3d(&position->position, &context->spheres[j].center, &delta);
				if (context->spheres[j].radius > 0.0)
				{
					ratio_squared = length_sq3f(&delta) / (context->spheres[j].radius * context->spheres[j].radius);
				}
				if (nearest_ratio_squared > ratio_squared)
				{
					nearest_ratio_squared = ratio_squared;
				}
			}

			real bonus = k_exclusion_sphere_bonus;
			if (1.f > nearest_ratio_squared)
			{
				bonus = (real)sqrt(nearest_ratio_squared) * k_exclusion_sphere_bonus;
			}
			position->score += bonus;
		}
	}

	// Reward positions with the requested uses and areas suited to actors on foot.
	for (short flag_position_index = 0; flag_position_index < count; flag_position_index++)
	{
		s_firing_position_candidate *position = &positions[flag_position_index];

		if (position->is_valid)
		{
			// Every usage flag must be preferred. A position with no flags also qualifies.
			if (context->uses_flag_bonus &&
				(context->preferred_flags & position->definition->usage_flags) == position->definition->usage_flags)
			{
				position->score += k_preferred_usage_bonus;
			}
			if (position->has_on_foot_bonus && actor->vehicle_index == NONE)
			{
				position->score += k_preferred_on_foot_area_bonus;
			}
		}
	}

	// Measure from the unit even when the vehicle supplies the heading and speed.
	if (context->prefers_forward_positions)
	{
		s_slot_object_view *object;

		if (actor->vehicle_index != NONE)
		{
			object = object_get(actor->vehicle_index);
		}
		else
		{
			object = object_get(actor->unit_index);
		}

		point3f origin;

		object_get_world_position(actor->unit_index, &origin);
		for (short forward_position_index = 0; forward_position_index < count; forward_position_index++)
		{
			s_firing_position_candidate *position = &positions[forward_position_index];

			if (position->is_valid)
			{
				vector3f delta;
				real distance_squared;

				vector3d_from_points3d(&origin, &position->position, &delta);
				distance_squared = delta.j * delta.j + delta.k * delta.k + delta.i * delta.i;
				// Within 30 units, straight ahead earns the full forward_score_weight or 10 by default.
				// Within 8 units, a turn over 45 degrees is flagged if the unit or vehicle moves faster
				// than 2.5 units per second or the search requires a forward approach.
				if (!(fabs(distance_squared) < k_real_epsilon) && k_forward_scoring_distance_squared > distance_squared)
				{
					real cosine = dot3f(&delta, &object->forward) / (real)sqrt(distance_squared);

					if ((context->requires_forward_approach ||
						object->velocity.j * object->velocity.j + object->velocity.k * object->velocity.k +
						object->velocity.i * object->velocity.i > k_forward_moving_speed_squared) &&
						k_forward_flag_distance_squared > distance_squared && cosine < k_cosine_45_degrees)
					{
						position->is_flagged = true;
						if (!context->allows_flagged_positions)
						{
							position->is_valid = false;
							continue;
						}
					}

					real scale = context->forward_score_weight > 0.f ?
						context->forward_score_weight * 0.5f : k_default_forward_score_scale;
					real bonus = scale;

					if (0.f > cosine)
					{
						bonus = scale - scale * cosine * -1.f;
					}
					else if (cosine > k_cosine_30_degrees)
					{
						bonus = ((cosine - k_cosine_30_degrees) * k_forward_cone_bonus_scale + 1.f) * scale;
					}
					position->score += bonus;
				}
			}
		}
	}

	// Compare both halves of the preferred reference together.
	if (context->has_preferred_position)
	{
		for (short preferred_position_index = 0; count > preferred_position_index; preferred_position_index++)
		{
			s_firing_position_candidate *position = &positions[preferred_position_index];

			if (*(long *)&position->reference == context->preferred_reference && position->is_valid)
			{
				position->score += k_preferred_position_bonus;
			}
		}
	}
}

// Returns true if the dynamic cover marker passes the angle test and both its point and
// normal convert to the path node's frame. The marker's up axis supplies the normal.
// It must point less than 45 degrees away from the direction from the target to the position.
// A failed angle test clears the position's cover side. On success, the caller gets the
// converted point and normal and the position's existing cover side, which can be zero.
static __forceinline bool firing_position_cover_side(s_firing_position_search_context *context,
	s_firing_position_candidate *position,
	point3f *point, vector3f *normal, char *side)
{
	s_object_marker *markers = context->cover_markers;

	if (!markers)
	{
		return false;
	}

	short cover_index = position->reference.entry_index;

	*normal = markers[cover_index].matrix.up;
	if (dot3f(&position->direct_target_direction, normal) > k_cosine_45_degrees)
	{
		if (!path_node_point_from_world(position->definition->binding_index, &markers[cover_index].matrix.position, point) ||
			!path_node_vector_from_world(position->definition->binding_index, normal, normal))
		{
			return false;
		}
		*side = (char)position->cover_side;
		return true;
	}
	else
	{
		position->cover_side = _cover_side_none;
		return false;
	}
}

// Adds 4 for a usable cover marker or corner. For scenario positions the 0.35-unit trace toward the
// target must hit a cover edge. In combat and inspection with a target, moves the candidate's position
// 0.15 units back from the corner and 0.25 units past it. Dynamic markers leave the point alone.
// @retail 0x25e430
void __stdcall firing_position_score_cover_edges(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	if (!context->needs_direct_target_direction)
	{
		return;
	}

	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];
		point3f point;
		vector3f normal;
		char side;

		if (!position->is_valid || !(position->definition->flags_low & k_firing_position_cover_flag))
		{
			continue;
		}

		// Find a cover corner along a scenario pathfinding edge, or validate a dynamic cover marker.
		if (!(position->reference.block_or_type & k_dynamic_firing_position_flag))
		{
			s_pathfinding_data *pathfinding = pathfinding_get_current_block();
			vector3f direction;
			s_path_trace_result trace;

			if (!pathfinding)
			{
				continue;
			}

			direction.i = position->direct_target_direction.i * -1.f;
			direction.j = position->direct_target_direction.j * -1.f;
			direction.k = position->direct_target_direction.k * -1.f;
			if (!path_trace_sectors(position->definition->sector_index, &position->definition->position,
					&trace, pathfinding, &position->definition->position, NONE,
					&direction, k_cover_trace_distance, 0) ||
				!trace.blocked || trace.edge_index == k_pathfinding_edge_none ||
				!(pathfinding->edges[trace.edge_index].flag_bytes[1] & k_pathfinding_edge_cover_flag))
			{
				continue;
			}

			s_firing_position_source_record *definition = position->definition;

			if (!firing_position_find_cover_corner(trace.edge_index, pathfinding, definition, &direction, &point, &normal, &side))
			{
				continue;
			}
		}
		else if (!firing_position_cover_side(context, position, &point, &normal, &side))
		{
			continue;
		}

		if (!side)
		{
			continue;
		}

		// Record the cover geometry, award the bonus, and shift scenario positions to the corner peek point.
		position->cover_side = side;
		position->cover_point = point;
		position->cover_normal = normal;
		position->score += k_usable_cover_bonus;
		if (!(position->reference.block_or_type & k_dynamic_firing_position_flag) && context->has_point &&
			(((s_firing_position_request *)context)->type == _firing_position_search_combat ||
				((s_firing_position_request *)context)->type == _firing_position_search_inspection) &&
			(side == _cover_side_right || side == _cover_side_left))
		{
			point3f peek_point;
			vector3f perpendicular;

			perpendicular.i = 0.f - normal.j;
			perpendicular.j = normal.i;
			perpendicular.k = 0.f;
			peek_point.x = point.x - normal.i * k_cover_peek_setback;
			peek_point.y = point.y - normal.j * k_cover_peek_setback;
			peek_point.z = point.z - normal.k * k_cover_peek_setback;
			switch (side)
			{
			case _cover_side_right:
				peek_point.x -= perpendicular.i * k_cover_peek_side_offset;
				peek_point.y -= perpendicular.j * k_cover_peek_side_offset;
				peek_point.z -= perpendicular.k * k_cover_peek_side_offset;
				break;
			case _cover_side_left:
				peek_point.x += (perpendicular.i * k_cover_peek_side_offset);
				peek_point.y += perpendicular.j * k_cover_peek_side_offset;
				peek_point.z += perpendicular.k * k_cover_peek_side_offset;
				break;
			}
			path_node_point_to_world(position->definition->binding_index, &peek_point, &position->position);
		}
	}
}

// Rewards positions near the inspection point. Both the path distance from that point and
// the approach clearance must meet the minimum. The bonus is 20 within the preferred path
// distance and falls to zero over the next 20 units. A nonpositive preference gives the
// full bonus at any qualifying distance.
// @retail 0x25e780
void __stdcall firing_position_score_inspection_range(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (position->is_valid &&
			!((real)context->minimum_inspection_distance > position->target_path_distance) &&
			!((real)context->minimum_inspection_distance > position->path_clearance))
		{
			real bonus = 0.f;
			real preferred_distance = (real)context->preferred_inspection_distance;

			if (preferred_distance <= 0.f || preferred_distance > position->target_path_distance)
			{
				bonus = k_inspection_range_bonus;
			}
			else
			{
				real difference = preferred_distance + k_inspection_falloff_distance - position->target_path_distance;
				if (difference > 0.f)
				{
					bonus = difference;
				}
			}

			position->score += bonus;
		}
	}
}

// Scores positions for finding a lost target or following a leader.
// A short approach earns 5 points when searching and 1 when following a leader.
// The bonus falls to zero over the second half of the travel range.
// With a target point, it scores distance and any requested match to a preferred direction.
// The visited-area check flags positions in areas already searched and all dynamic positions.
// @retail 0x25e800
void __stdcall firing_position_score_search_area(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	long prop_ref_index = NONE;
	short cached_zone_index = NONE;
	short cached_area_index = NONE;
	bool cached_area_visited = false;
	bool score_direct_direction = false;
	bool score_path_direction = false;

	// Compare directions only when the search supplied a nonzero preference.
	if (context->has_preferred_direction && length_sq3f(&context->preferred_direction) > 0.f)
	{
		score_direct_direction = context->needs_direct_target_direction;
		score_path_direction = context->needs_target_path_direction;
	}

	if (context->checks_visited_areas)
	{
		prop_ref_index = context->search_prop_ref_index;
	}

	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		// Reuse the last area test. Dynamic positions always count as visited.
		if (prop_ref_index != NONE)
		{
			short zone_index = position->reference.block_or_type;
			bool visited = true;

			if (!(zone_index & k_dynamic_firing_position_flag))
			{
				short area = NONE;
				s_reference reference = position->reference;
				s_firing_position_definition_view *position_definition = firing_position_resolve_reference(reference);
				if (position_definition)
				{
					area = position_definition->area_index;
				}

				if (zone_index != cached_zone_index || area != cached_area_index)
				{
					cached_area_visited = prop_search_has_visited_area(
						prop_node_get(prop_ref_index)->prop_index, zone_index, area);
					cached_zone_index = zone_index;
					cached_area_index = area;
				}
				visited = cached_area_visited;
			}

			if (visited)
			{
				position->is_flagged = true;
				if (!context->allows_flagged_positions)
				{
					position->is_valid = false;
					continue;
				}
			}
		}

		if (position->is_valid)
		{
			// Score proximity to the actor along the approach path.
			real approach_bonus = k_search_approach_bonus;
			if (context->is_following_leader)
			{
				approach_bonus = 1.f;
			}

			if (!(context->travel_score_range * 0.5f > position->approach_length))
			{
				if (context->travel_score_range > position->approach_length)
				{
					approach_bonus = (context->travel_score_range - position->approach_length) *
						(1.f / (context->travel_score_range * 0.5f)) * approach_bonus;
				}
				else
				{
					approach_bonus = 0.f;
				}
			}
			position->score += approach_bonus;

			if (context->has_point)
			{
				// Proximity earns up to 5. At 20 units or more only followers escape a flag.
				if (k_search_target_distance_limit > position->target_path_distance)
				{
					position->score = (k_search_target_distance_limit - position->target_path_distance) *
						k_search_target_bonus_per_unit + position->score;
				}
				else if (!context->is_following_leader)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
						continue;
					}
				}

				// Each enabled direction earns 15 times the dot product times the square root of 2.
				// A negative dot product flags the position instead.
				if (score_path_direction)
				{
					real dot = dot3f(&position->target_path_direction, &context->preferred_direction);
					real direction_bonus = 0.f;

					if (0.f > dot)
					{
						position->is_flagged = true;
						if (!context->allows_flagged_positions)
						{
							position->is_valid = false;
							continue;
						}
					}
					else
					{
						dot *= k_sqrt_two;
						if (0.f > dot)
						{
							dot = 0.f;
						}
						direction_bonus = dot * k_search_direction_weight;
					}
					position->score += direction_bonus;
				}

				// Test the straight bearing separately, even when the path starts in the preferred direction.
				if (score_direct_direction)
				{
					real dot = dot3f(&position->direct_target_direction, &context->preferred_direction);

					if (0.f > dot)
					{
						position->is_flagged = true;
						if (!context->allows_flagged_positions)
						{
							position->is_valid = false;
						}
					}
					else
					{
						dot *= k_sqrt_two;
						if (0.f > dot)
						{
							dot = 0.f;
						}
						position->score += dot * k_search_direction_weight;
					}
				}
			}
		}
	}
}

// Returns the dot product of two vectors.
// Written this way to match the original's code: in double precision and in this order.
PRIVATE __forceinline double vector3d_dot_product_double(vector3f const *first, vector3f const *second)
{
	double product = (double)second->k * first->k;
	product += (double)first->j * second->j;
	product += (double)second->i * first->i;
	return product;
}

// Weights the score by how closely the bearing from the target follows the preferred direction.
// Only combat uses this rule. It requests no route from the target, so the search measures
// the straight bearing. Either parallel direction keeps the full score. A perpendicular
// bearing reduces it to zero. When the actor falls back to the position it already owns,
// the search skips the direction measurement. The direction stays zero, so this rule
// reduces the score to zero if the direction tests below apply.
// @retail 0x25eb00
void __stdcall firing_position_weight_alignment(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	if (context->has_point && context->needs_target_path_direction && context->has_preferred_direction)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *position = &positions[i];

			if (position->is_valid)
			{
				position->score *= (real)fabs(vector3d_dot_product_double(
					&context->preferred_direction, &position->target_path_direction));
			}
		}
	}
}

// Scores the length of the approach. The bonus rises linearly from zero at the minimum
// toward 8 at twice that distance. If the travel score range extends farther, the bonus
// reaches 8 and falls linearly to zero at the end of that range. Otherwise it drops to
// zero at twice the minimum.
static inline real firing_position_travel_bonus(
	s_firing_position_search_context const *context, s_firing_position_candidate const *position)
{
	real bonus = 0.f;
	if (context->minimum_travel_distance > position->approach_length)
	{
		return bonus;
	}
	if (context->minimum_travel_distance * 2.f > position->approach_length)
	{
		bonus = (position->approach_length - context->minimum_travel_distance) / context->minimum_travel_distance * k_reposition_travel_bonus;
	}
	else if (context->travel_score_range > position->approach_length)
	{
		bonus = (context->travel_score_range - position->approach_length) * k_reposition_travel_bonus /
			(context->travel_score_range - context->minimum_travel_distance * 2.f);
	}
	return bonus;
}

// Adds firing_position_travel_bonus and up to 10 for straight-line distance to the target.
// The distance bonus rises from zero at the minimum to 10 at the preferred distance.
// @retail 0x25eb70
void __stdcall firing_position_score_reposition_distance(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (position->is_valid)
		{
			position->score += firing_position_travel_bonus(context, position);

			if (context->has_point)
			{
				real distance_bonus;

				if (context->minimum_target_distance * context->minimum_target_distance > position->target_distance_squared)
				{
					distance_bonus = 0.f;
				}
				else if (context->preferred_target_distance * context->preferred_target_distance >
					position->target_distance_squared)
				{
					distance_bonus = (real)((sqrt(position->target_distance_squared) - context->minimum_target_distance) *
						k_reposition_distance_bonus / (context->preferred_target_distance - context->minimum_target_distance));
				}
				else
				{
					distance_bonus = k_reposition_distance_bonus;
				}
				position->score += distance_bonus;
			}
		}
	}
}

// Gives up to 8 for a short way, 0 at the end of the travel range. When the search is restricted to an area,
// flags the positions outside it.
// @retail 0x25ec90
void __stdcall firing_position_score_area_proximity(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	if (context->travel_score_range > 0.f)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *position = &positions[i];

			if (position->is_valid)
			{
				real bonus = (1.f - position->approach_length / context->travel_score_range) * k_area_approach_bonus;
				if (0.f > bonus)
				{
					bonus = 0.f;
				}
				position->score += bonus;
			}
		}
	}

	if (context->restricts_to_area)
	{
		for (short j = 0; j < count; j++)
		{
			s_firing_position_candidate *position = &positions[j];

			if (position->is_valid)
			{
				if ((position->reference.block_or_type & k_dynamic_firing_position_flag) ||
					position->reference.block_or_type != context->required_zone_index ||
					position->definition->area_index != context->required_area_index)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
					}
				}
			}
		}
	}
}

// Gives up to 8 points for a short route from the target to the candidate.
// The bonus falls to zero at a route length of 20 units.
// @retail 0x25ed60
void __stdcall firing_position_score_target_proximity(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (position->is_valid)
		{
			real proximity_bonus = position->target_path_distance * k_target_proximity_distance_reciprocal;
			proximity_bonus = (1.f - proximity_bonus) * k_target_proximity_bonus;
			if (0.f > proximity_bonus)
			{
				proximity_bonus = 0.f;
			}
			position->score = proximity_bonus + position->score;
		}
	}
}

// Flags approaches that pass closer than 40 percent of the current distance to the threat.
// Clearance earns 8 points at 80 percent of that distance or above, including FLT_MAX.
// A ground route with no point to avoid (repeller) reports zero and fails the 40 percent test.
// Both tests require a target point at a positive distance.
// @retail 0x25edd0
void __stdcall firing_position_score_threat_clearance(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	if (context->has_point && context->target_distance > 0.f)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *position = &positions[i];

			if (position->is_valid)
			{
				real clearance_ratio;

				if (position->path_clearance < k_real_maximum)
				{
					clearance_ratio = position->path_clearance / (context->target_distance * k_threat_full_clearance_fraction);
				}
				else
				{
					clearance_ratio = 1.f;
				}
				if (0.5f > clearance_ratio)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
						continue;
					}
				}
				if (0.f > clearance_ratio)
				{
					clearance_ratio = 0.f;
				}
				else if (clearance_ratio > 1.f)
				{
					clearance_ratio = 1.f;
				}
				position->score += clearance_ratio * k_threat_clearance_bonus;
			}
		}
	}
}

/* Rewards positions within weapon range, on the target's path node and clear of lines to avoid.
   Uses the actor's weapon settings or, in a vehicle without those settings, the rider weapon with the
   shortest maximum firing range. Awards 10 points up to 80 percent of that range and less beyond it, plus
   up to 10 for being at least 2 units inside the preferred range.
   Matching path nodes earn 20, even when both are NONE. Clearance can earn another 6. */
// @retail 0x25eea0
void __stdcall firing_position_score_weapon_range(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	s_character_weapon_settings *weapon = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);

	// Fall back to the shortest-range weapon controlled by a biped rider when the actor has no weapon settings.
	if (!weapon)
	{
		s_actor_view *actor = actor_get(actor_index);
		s_object_child_iterator iterator;

		if (actor->vehicle_index == NONE)
		{
			return;
		}

		unit_rider_iterator_begin(&iterator, actor->vehicle_index);
		while (unit_rider_iterator_next(&iterator))
		{
			long unit_index = iterator.child_index;
			// The slot view of the same unit gives both its type and the actor controlling it.
			s_slot_object_view *unit = (s_slot_object_view *)unit_weapon_view_get(unit_index);

			if (unit->type == _object_kind_biped)
			{
				long unit_weapon_index = unit_find_controlled_weapon(unit_index);

				if (unit_weapon_index != NONE)
				{
					long tag_index = unit_weapon_view_get(unit_weapon_index)->tag_index;
					long owner_index = unit->actor_index;
					s_character_weapon_settings *candidate = (s_character_weapon_settings *)
						actor_get_character_weapon_settings(owner_index != NONE ? owner_index : actor_index, tag_index);

					if (candidate && (!weapon || weapon->maximum_firing_range > candidate->maximum_firing_range))
					{
						weapon = candidate;
					}
				}
			}
		}

		if (!weapon)
		{
			return;
		}
	}

	// Apply any style override to the weapon's preferred minimum and maximum ranges.
	s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
	real maximum_range = weapon->default_maximum_range;
	real minimum_range = weapon->default_minimum_range;

	if (style)
	{
		short range_index = style->block_indices[_style_weapon_range_block] <= 0 ?
			style->default_index : style->block_indices[_style_weapon_range_block] - 1;

		switch (range_index)
		{
		case _weapon_range_first_override:
			maximum_range = weapon->first_override_maximum_range;
			minimum_range = weapon->first_override_minimum_range;
			break;
		case _weapon_range_second_override:
			maximum_range = weapon->second_override_maximum_range;
			minimum_range = weapon->second_override_minimum_range;
			break;
		}
	}

	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (!position->is_valid)
		{
			continue;
		}

		// First compare straight-line range with the limit for firing.
		if (context->has_point)
		{
			real distance = (real)sqrt(position->target_distance_squared);

			if (weapon->maximum_firing_range > 0.f)
			{
				real full_bonus_range = weapon->maximum_firing_range * k_weapon_full_range_fraction;

				position->score += full_bonus_range > distance ? k_weapon_range_bonus :
					k_weapon_range_bonus * (full_bonus_range / distance);
			}

			// When a minimum applies, use the smaller margin to either end of the preferred range.
			if (maximum_range > 0.f && maximum_range > distance)
			{
				real margin;

				if (!(minimum_range > context->character_minimum_range))
				{
					minimum_range = context->character_minimum_range;
				}
				margin = maximum_range - distance;
				if (minimum_range > 0.f && margin > distance - minimum_range)
				{
					margin = distance - minimum_range;
				}
				real bonus = 0.f;
				if (margin > k_preferred_range_margin)
				{
					bonus = k_preferred_range_bonus;
				}
				else if (margin > 0.f)
				{
					bonus = k_preferred_range_bonus * (margin / k_preferred_range_margin);
				}
				position->score += bonus;
			}

			// Matching path node bindings earn 20 points, including when both are NONE.
			if (position->definition->binding_index == context->target_binding_index)
			{
				position->score += k_matching_binding_bonus;
			}
		}

		// Score lateral clearance from forward projections onto clearance lines.
		if (context->clearance_line_count > 0)
		{
			real nearest_squared = k_real_maximum;

			for (short j = 0; j < context->line_count; j++)
			{
				if (context->lines[j].type == _search_line_clearance)
				{
					vector3f const *direction = &context->lines[j].direction;
					vector3f offset;
					real projection;

					vector3d_from_points3d(&context->lines[j].point, &position->position, &offset);
					projection = dot3f(direction, &offset);
					if (projection > 0.f)
					{
						vector3f perpendicular_offset;
						real negative_projection = 0.f - projection;

						perpendicular_offset.i = direction->i * negative_projection + offset.i;
						perpendicular_offset.j = direction->j * negative_projection + offset.j;
						perpendicular_offset.k = negative_projection * direction->k + offset.k;
						real length_squared = length_sq3f(&perpendicular_offset);

						if (nearest_squared > length_squared)
						{
							nearest_squared = length_squared;
						}
					}
				}
			}

			// At 3.5 units the bonus jumps from a quarter of the distance to 6.
			// No qualifying projection also earns 6.
			real bonus = k_clearance_line_bonus;

			if (k_clearance_line_distance_squared > nearest_squared)
			{
				bonus = (real)sqrt(nearest_squared) * k_clearance_line_bonus_per_unit;
			}
			position->score += bonus;
		}
	}
}

/* Rewards short approaches, proximity to the leader or allies, and positions clear of lines
   of fire. A short approach earns up to 12 points. Beyond weapon range the maximum can drop
   to 4. Searches that favor forward movement skip all these rules. */
// @retail 0x25f290
void __stdcall firing_position_score_squad_spacing(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	s_actor_view *actor = actor_get(actor_index);
	short i;
	bool scored_leader_proximity = false;

	if (context->prefers_forward_positions)
	{
		return;
	}

	// Scale the approach-distance weight down when the target is beyond maximum firing range.
	real weight = k_squad_approach_maximum_weight;

	if (context->has_point)
	{
		/* Keep this weapon lookup out of line to match the original's code. */
#pragma inline_depth(0)
		s_character_weapon_settings *weapon = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
#pragma inline_depth()

		if (weapon)
		{
			if (!(context->target_distance > weapon->maximum_firing_range * k_squad_approach_range_scale))
			{
				if (context->target_distance > weapon->maximum_firing_range)
				{
					weight = (1.f - (context->target_distance - weapon->maximum_firing_range) * weapon->maximum_firing_range * 2.f) * weight;
				}
			}
			else
			{
				weight = k_squad_approach_minimum_weight;
			}
			if (!(weight > k_squad_approach_minimum_weight))
			{
				weight = k_squad_approach_minimum_weight;
			}
		}
	}

	// Award up to weight points for a short approach within the travel score range.
	if (weight > 0.f)
	{
		for (i = 0; i < count; i++)
		{
			s_firing_position_geometry *geometry = &positions[i].geometry;

			if (positions[i].is_valid && context->travel_score_range > geometry->approach_length)
			{
				real fraction = geometry->approach_length / context->travel_score_range;

				positions[i].score += MAX(0.f, 1.f - fraction) * weight;
			}
		}
	}

	// Score proximity to a nonhostile squad leader when the squad order follows one.
	if (actor->squad_index != NONE)
	{
		// This lookup stays written out because inlining squad_get can change register allocation.
		s_squad_datum *squad = (s_squad_datum *)(g_squads->data + (actor->squad_index & k_record_pool_index_mask) * sizeof(s_squad_datum));
		s_scenario_order *order = squad->order_index != NONE ?
			&g_scenario->orders[squad->order_index] : NULL;

		if (order && ((order->flags & k_order_target_player_flag) ||
			((order->flags & k_order_use_squad_areas_flag) && order->area_squad_index != NONE)) &&
			squad->target_object_index != NONE &&
			!game_is_team_hostile(actor->team, object_get(squad->target_object_index)->team))
		{
			long leader_object_index = squad->target_object_index;
			real inner_squared;
			real outer_squared;
			point3f origin;

			actor_follow_squared_distances(actor_index, leader_object_index, &inner_squared, &outer_squared);
			real inner = (real)sqrt((double)inner_squared);
			real outer = (real)sqrt((double)outer_squared);
			object_get_world_position(leader_object_index, &origin);
			for (i = 0; i < count; i++)
			{
				s_firing_position_geometry *geometry = &positions[i].geometry;

				if (positions[i].is_valid)
				{
					vector3f delta;
					real distance;
					real bonus = k_leader_proximity_bonus;

					vector3d_from_points3d(&origin, &geometry->position, &delta);
					distance = magnitude3d(&delta);
					// The leader bonus falls from 12 toward zero between the two follow distances.
					// At the outer distance it jumps back to 12, as in the original.
					if (!(inner > distance) && outer > distance)
					{
						bonus = (1.f - (distance - inner) / (outer - inner)) * k_leader_proximity_bonus;
					}
					positions[i].score += bonus;
				}
			}
			scored_leader_proximity = true;
		}
	}

	// Check lines of fire from allies and players. Without a leader bonus, also score ally proximity.
	if (context->firing_line_count > 0)
	{
		for (i = 0; i < count; i++)
		{
			s_firing_position_candidate *position = &positions[i];
			s_firing_position_geometry *geometry = &position->geometry;
			short player_line_risk = _firing_line_clear;
			short ally_line_risk = _firing_line_clear;
			short behind_ally_risk = _firing_line_clear;

			if (!position->is_valid)
			{
				continue;
			}

			real nearest = k_real_maximum;

			for (short j = 0; j < context->line_count; j++)
			{
				short type = context->lines[j].type;
				real distance = 0.f;

				if (type == _search_line_ally || type == _search_line_player)
				{
					short risk = ai_rate_firing_line_proximity(&context->lines[j].point,
						&context->lines[j].direction, &geometry->position, &distance, NULL);

					if (nearest > distance)
					{
						nearest = distance;
					}
					if (context->lines[j].type == _search_line_ally)
					{
						if (ally_line_risk <= risk)
						{
							ally_line_risk = risk;
						}
					}
					else if (context->lines[j].type == _search_line_player)
					{
						if (player_line_risk <= risk)
						{
							player_line_risk = risk;
						}
					}

					// Only a clear firing line gets a second test for standing behind the ally
					// as seen from the target.
					if (risk == _firing_line_clear && context->needs_direct_target_direction)
					{
						risk = ai_rate_firing_line_proximity(&context->lines[j].point,
							&geometry->direct_target_direction, &geometry->position, NULL, NULL);
						if (behind_ally_risk <= risk)
						{
							behind_ally_risk = risk;
						}
					}
				}
			}

			// Avoiding players' lines takes priority over actors' lines for the first 10 points.
			// The second test is worth up to 6 more.
			positions[i].score += player_line_risk >= _firing_line_direct ? 0.f :
				player_line_risk >= _firing_line_near ? k_near_player_line_bonus :
				ally_line_risk >= _firing_line_direct ? k_direct_ally_line_bonus :
				ally_line_risk >= _firing_line_near ? k_near_ally_line_bonus : k_clear_firing_line_bonus;
			positions[i].score += behind_ally_risk >= _firing_line_direct ? 0.f :
				behind_ally_risk >= _firing_line_near ? k_near_ally_rear_line_bonus : k_clear_ally_rear_line_bonus;

			// Without a leader bonus, characters that stay near allies earn 10 within 3 horizontal
			// units of the nearest firing line origin. The bonus falls to zero at 15 units.
			// A firing line with almost no horizontal direction counts as zero distance.
			if (!scored_leader_proximity)
			{
				long tag_index = actor->character_index;

				// Inherit the first movement block defined by the character or a parent.
				// The block address points to bytes. Its first field holds all 32 movement flags.
				while (tag_index != NONE)
				{
					s_character_definition *character = (s_character_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;

					if (character->movement_settings.count > 0)
					{
						if (character->movement_settings.address &&
							(((s_path_radius_block *)character->movement_settings.address)->flags &
								k_character_movement_stay_near_allies_flag) &&
							k_ally_proximity_limit > nearest)
						{
							real ally_proximity_bonus = k_ally_proximity_bonus;

							if (nearest > k_ally_full_bonus_distance)
							{
								ally_proximity_bonus *= 1.f - (nearest - k_ally_full_bonus_distance) * k_ally_proximity_falloff_reciprocal;
							}
							positions[i].score += ally_proximity_bonus;
						}
						break;
					}
					tag_index = character->parent_index;
				}
			}
		}
	}
}
#pragma inline_depth(255)

// Gets the actor record for the flight access test.
// Unlike actor_get, this lookup is forced inline.
PRIVATE __forceinline s_actor_view *firing_position_get_actor(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
}

// Scores flight access and returns true if the candidate remains valid.
// When the actor must fly there, a clear flight to the position or to a cached flight point
// in a group linked to its area earns 15 points. Otherwise the rule flags the position.
// With no candidate, adds 15 to the remaining possible bonus if flight may apply and returns true.
// @retail 0x25fb60
bool __stdcall firing_position_score_access(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position)
{
	s_actor_view *actor = firing_position_get_actor(actor_index);

	if (context->uses_flight_paths ||
		(context->checks_perch_flight && (!position || position->is_perch)) ||
		(context->can_fly_without_landing && (!position || position->skips_landing)))
	{
		if (!position)
		{
			context->remaining_score_bonus += k_flight_access_bonus;
		}
		else if (position->is_valid)
		{
			if (firing_position_has_flight_access(context->flight_origin, actor->vehicle_index,
				position->definition, position->reference, &context->flight_point_cache))
			{
				position->score += k_flight_access_bonus;
			}
			else
			{
				position->is_flagged = true;
				if (!context->allows_flagged_positions)
				{
					position->is_valid = false;
				}
			}
		}
	}
	bool result = true;
	if (position)
	{
		result = position->is_valid;
	}
	return result;
}

// Scores how well a search point is hidden from the actor and returns true if it remains valid.
// Followers skip the scoring. Otherwise points outside clear view or at least 6 units away by
// path earn 30 points plus 15 if visible points are allowed. If visible points are forbidden,
// clear points closer than 6 units are flagged.
// With no candidate, returns false to prevent an early stop, even for followers.
// @retail 0x25fc30
bool __stdcall firing_position_score_search_visibility(
	long unused_actor_index,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	bool result;
	if (position)
	{
		if (!context->is_following_leader)
		{
			long current_time = g_game_time_globals->game_time;
			short seen_count = 0;
			long last_seen_time = NONE;
			s_game_time_globals *game_time_globals = g_game_time_globals;
			bool is_unseen = true;

			// A nearby point in clear view counts as seven sightings on this tick.
			// Every other point counts as unseen.
			if (position->visibility_rating == _sight_clear && position->approach_length < k_search_visibility_approach_distance)
			{
				last_seen_time = current_time;
				seen_count = k_search_visible_count;
				is_unseen = false;
			}

			// Prefer unseen positions. A stricter search also flags visible ones.
			if (context->allows_visible_points)
			{
				if (is_unseen)
				{
					position->score += k_search_unseen_bonus;
				}
			}
			else if (!is_unseen)
			{
				position->is_flagged = true;
				if (!context->allows_flagged_positions)
				{
					position->is_valid = false;
				}
			}

			if (position->is_valid)
			{
				// These two bonuses are all or nothing with the sighting history above.
				real maximum_seconds = k_search_unseen_seconds;
				real time_bonus = 0.f;

				if (last_seen_time != NONE)
				{
					long maximum_ticks = real_to_long(game_time_globals->ticks_per_second * maximum_seconds);

					if (last_seen_time + maximum_ticks < current_time)
					{
						goto use_full;
					}
					if (last_seen_time < current_time)
					{
						time_bonus = (current_time - last_seen_time) * game_time_globals->seconds_per_tick;
					}
				}
				else
				{
use_full:
					time_bonus = maximum_seconds;
				}
				position->score += time_bonus;

				real count_bonus = 0.f;
				if (seen_count < k_search_seen_count_limit)
				{
					count_bonus = (k_search_seen_count_limit - seen_count) * k_search_bonus_per_missing_sighting;
				}
				position->score += count_bonus;
			}
		}

		result = position->is_valid;
	}
	else
	{
		result = false;
	}

	return result;
}

// Scores concealment from the threat and returns true if the position remains valid.
// A line blocked close to the position earns the most. Off a perch, clear views are flagged.
// Partial views off a perch are flagged unless the position has the cover flag, even if the
// earlier corner test found no usable corner.
// With no candidate, allows an early stop and counts up to 15 more points if there is a target point.
// @retail 0x25fd50
bool __stdcall firing_position_score_concealment(
	long unused_actor_index,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	if (context->has_point)
	{
		if (!position)
		{
			context->remaining_score_bonus += k_concealment_maximum_bonus;
		}
		else
		{
			real bonus = 0.f;

			// A perch still earns some credit in plain sight.
			if (position->is_perch)
			{
				switch (position->visibility_rating)
				{
				case _sight_blocked_near_source:
					bonus = k_concealment_maximum_bonus;
					break;
				case _sight_blocked_near_target:
					bonus = k_perch_blocked_near_target_bonus;
					break;
				case _sight_clear:
				case _sight_partial:
					bonus = k_exposed_perch_bonus;
					break;
				case _sight_blocked:
					bonus = k_blocked_perch_bonus;
					break;
				}
			}
			else
			{
				// Elsewhere only the cover flag excuses partial exposure.
				switch (position->visibility_rating)
				{
				case _sight_blocked_near_source:
					bonus = k_concealment_near_source_bonus;
					break;
				case _sight_blocked:
					bonus = k_concealment_blocked_bonus;
					break;
				case _sight_blocked_near_target:
					bonus = k_concealment_near_target_bonus;
					break;
				case _sight_partial:
					if (position->definition->flags_low & k_firing_position_cover_flag)
					{
						break;
					}
					/* fall through */
				case _sight_clear:
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
					}
					break;
				}
			}

			position->score += bonus;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->is_valid;
}

// Scores the view when repositioning and returns true if the position remains valid.
// Gives 10 for a clear view and 2 for a partial or general blocked view, including invisible clusters.
// With no candidate, allows an early stop and counts up to 10 more points if there is a target point.
// @retail 0x25fe50
bool __stdcall firing_position_score_reposition_visibility(
	long unused_actor_index,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	if (context->has_point)
	{
		if (!position)
		{
			context->remaining_score_bonus += k_reposition_clear_view_bonus;
		}
		else
		{
			real bonus = 0.f;

			switch (position->visibility_rating)
			{
			case _sight_partial:
			case _sight_blocked:
				bonus = k_reposition_obscured_view_bonus;
				break;
			case _sight_clear:
				bonus = k_reposition_clear_view_bonus;
				break;
			case _sight_blocked_near_source:
			case _sight_blocked_near_target:
				bonus = 0.f;
				break;
			}

			position->score += bonus;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->is_valid;
}

// Scores the view of the place to inspect and returns true if the position remains valid.
// Gives 20 for a clear view and 10 for a partial one. A position without a view is flagged
// unless it is at least 7.5 units nearer to the place than the actor is now.
// With no candidate, allows an early stop and counts up to 20 more points if there is a target point.
// @retail 0x25fee0
bool __stdcall firing_position_score_inspection_visibility(
	long unused_actor_index,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	if (context->has_point)
	{
		if (!position)
		{
			context->remaining_score_bonus += k_inspection_clear_view_bonus;
		}
		else
		{
			// Kept through a reference to match the original's code.
			real bonus_storage = 0.f;
			real &bonus = bonus_storage;

			switch (position->visibility_rating)
			{
			case _sight_clear:
				bonus = k_inspection_clear_view_bonus;
				break;
			case _sight_partial:
				bonus = k_inspection_partial_view_bonus;
				break;
			default:
				{
					real maximum_distance = context->target_distance - k_inspection_minimum_gain;
					if (maximum_distance < 0.f || position->target_distance_squared > maximum_distance * maximum_distance)
					{
						position->is_flagged = true;
						if (!context->allows_flagged_positions)
						{
							position->is_valid = false;
						}
					}
				}
				break;
			}

			position->score += bonus;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->is_valid;
}

// Scores the view of the target and returns true if the position remains valid.
// Gives 15 for a clear view and 5 for a partial one, and flags positions without a view.
// When the search allows blocked views it gives only 6 and 2.5 and flags none.
// With no candidate, allows an early stop and counts the clear-view bonus if there is a target point.
// @retail 0x25ff90
bool __stdcall firing_position_score_combat_visibility(
	long unused_actor_index,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	if (context->has_point)
	{
		if (!position)
		{
			context->remaining_score_bonus += context->allows_blocked_views ? k_optional_clear_view_bonus : k_combat_clear_view_bonus;
		}
		else
		{
			real bonus = 0.f;

			switch (position->visibility_rating)
			{
			default:
				if (!context->allows_blocked_views)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
					}
				}
				break;
			case _sight_partial:
				bonus = context->allows_blocked_views ?
					k_optional_partial_view_bonus : k_combat_partial_view_bonus;
				break;
			case _sight_clear:
				bonus = context->allows_blocked_views ? k_optional_clear_view_bonus : k_combat_clear_view_bonus;
				break;
			}

			position->score += bonus;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->is_valid;
}

// Applies the first table of rules to the candidate array.
// @retail 0x260060
void firing_position_score_candidates(
	long actor_index,
	short candidate_count,
	s_firing_position_search_context *context,
	s_firing_position_candidate *positions)
{
	for (firing_position_pre_evaluator *evaluator = g_firing_position_pre_evaluator_table; evaluator->proc; evaluator++)
	{
		if ((1 << context->type) & evaluator->flags)
		{
			evaluator->proc(actor_index, context, candidate_count, positions);
		}
	}
}

// Applies the second table to one candidate and returns true if every applicable rule accepts it.
// Stops at the first rejection.
// @retail 0x2600a0
bool firing_position_finalize_candidate(
	long actor_index,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	bool result = true;

	for (firing_position_post_evaluator *evaluator = g_firing_position_post_evaluator_table;
		result && evaluator->proc; evaluator++)
	{
		if ((1 << context->type) & evaluator->flags)
		{
			result = evaluator->proc(actor_index, context, position);
		}
	}

	return result;
}

// Returns true if the first candidate ranks below the second. Valid candidates come first.
// Among candidates of equal validity, unflagged ones come first. A higher score breaks a tie.
// Both indices refer to g_firing_position_candidate_table.
// @retail 0x2600e0
bool __stdcall firing_position_is_ranked_lower(
	long first_index,
	long second_index,
	void *unused)
{
	s_firing_position_candidate *first_candidate = &g_firing_position_candidate_table[first_index];
	s_firing_position_candidate *second_candidate = &g_firing_position_candidate_table[second_index];

	if (first_candidate->is_valid != second_candidate->is_valid)
	{
		// Keep the signed comparison for both flag keys in the original compiler.
		return (first_candidate->is_valid ? -1 : 1) > 0;
	}
	if (first_candidate->is_flagged != second_candidate->is_flagged)
	{
		return (first_candidate->is_flagged ? 1 : -1) > 0;
	}
	if (first_candidate->score > second_candidate->score)
	{
		return false;
	}
	if (second_candidate->score > first_candidate->score)
	{
		return true;
	}
	return false;
}

firing_position_pre_evaluator g_firing_position_pre_evaluator_table[k_firing_position_pre_evaluator_count] =
{
	{k_firing_position_search_all_mask, firing_position_apply_common_scores},
	{k_firing_position_search_combat_flag, firing_position_score_weapon_range},
	{k_firing_position_search_combat_flag | k_firing_position_search_cover_flag |
		k_firing_position_search_inspection_flag | k_firing_position_search_avoid_hazard_flag,
		firing_position_score_squad_spacing},
	{k_firing_position_search_combat_flag, firing_position_weight_alignment},
	{k_firing_position_search_squad_area_flag, firing_position_score_area_proximity},
	{k_firing_position_search_after_search_flag, firing_position_score_target_proximity},
	{k_firing_position_search_retreat_flag | k_firing_position_search_reposition_flag, firing_position_score_reposition_distance},
	{k_firing_position_search_target_or_leader_flag, firing_position_score_search_area},
	{k_firing_position_search_inspection_flag, firing_position_score_inspection_range},
	{k_firing_position_search_retreat_flag | k_firing_position_search_cover_flag, firing_position_score_threat_clearance},
	{k_firing_position_search_combat_flag | k_firing_position_search_cover_flag |
		k_firing_position_search_inspection_flag, firing_position_score_cover_edges},
};

firing_position_post_evaluator g_firing_position_post_evaluator_table[] =
{
	{k_firing_position_search_combat_flag | k_firing_position_search_avoid_hazard_flag, firing_position_score_combat_visibility},
	{k_firing_position_search_inspection_flag, firing_position_score_inspection_visibility},
	{k_firing_position_search_retreat_flag | k_firing_position_search_cover_flag, firing_position_score_concealment},
	{k_firing_position_search_target_or_leader_flag, firing_position_score_search_visibility},
	{k_firing_position_search_reposition_flag, firing_position_score_reposition_visibility},
	{k_firing_position_search_all_mask, firing_position_score_access},
	{0, NULL},
};

bool (__stdcall *g_firing_position_candidate_comparator)(long, long, void *) = firing_position_is_ranked_lower;

// Rates the line of sight as clear, blocked near the source or blocked elsewhere.
// If the clusters cannot see each other, returns blocked without tracing.
// A hit within one unit of the source counts as near only if the line itself is at least
// that long. Actors in vehicles ignore vehicles on this trace.
static __forceinline short target_sight_type(point3f const *origin, short origin_cluster, short target_cluster,
	point3f const *target, bool in_vehicle)
{
	short rating;
	if (structure_cluster_is_potentially_visible(origin_cluster, target_cluster))
	{
		s_collision_test_result collision;
		collision.material_type = NONE;
		long flags = k_collision_ai_sight_any_hit_mask;
		if (in_vehicle)
		{
			flags = k_collision_ai_sight_any_hit_without_vehicles_mask;
		}
		vector3f direction;
		vector3d_from_points3d(origin, target, &direction);
		if (!collision_trace_line(flags, origin, &direction, NONE, NONE, &collision))
		{
			rating = _sight_clear;
		}
		else
		{
			real fraction = collision.t;
			vector3f offset;
			vector3d_from_points3d(origin, target, &offset);
			real distance = (real)sqrt(length_sq3f(&offset));
			if (distance < k_sight_near_source_distance)
			{
				rating = _sight_blocked;
			}
			else if (distance * fraction < k_sight_near_source_distance)
			{
				rating = _sight_blocked_near_source;
			}
			else
			{
				rating = _sight_blocked;
			}
		}
	}
	else
	{
		rating = _sight_blocked;
	}
	return rating;
}

// Rates the view from the candidate to the target. Only a search for a lost target
// reverses the test. It looks from the actor's head to the candidate's predicted
// standing aim point. It reports blocked without a trace if the approach is at least 6 units long.
// @retail 0x25f7b0
void __stdcall firing_position_classify_visibility(
	long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *candidate)
{
	s_actor_view *actor = actor_get(actor_index);
	short search_type = ((s_firing_position_request *)context)->type;

	// When searching without a leader, test what the actor can see from its current position.
	if (search_type == _firing_position_search_target_or_leader && !context->is_following_leader)
	{
		if (candidate->approach_length < k_search_visibility_approach_distance)
		{
			point3f sight_point;
			actor_predict_aim_origin(actor->unit_index, _aim_origin_standing, &candidate->position, NULL, NULL, &sight_point);
			long position_cluster;
			if (candidate->definition->flags_low & k_firing_position_cluster_lookup_flag)
			{
				position_cluster = structure_find_cluster_above_point(g_loaded_level_section, &candidate->position);
			}
			else
			{
				position_cluster = candidate->definition->cluster_index;
			}
			candidate->visibility_rating = target_sight_type(&actor->head_position, actor->object_location.cluster_index,
				(short)position_cluster, &sight_point, actor->vehicle_index != NONE);
		}
		else
		{
			candidate->visibility_rating = _sight_blocked;
		}
	}
	else
	{
		long probe_mode = _sight_probe_center;
		void const *weapon_offset;
		vector3f const *facing;
		vector3f target_direction;
		long aim_mode;

		// Retreat and cover start crouched. Other searches use the weapon offset when available.
		if (search_type == _firing_position_search_retreat || search_type == _firing_position_search_cover)
		{
			aim_mode = _aim_origin_crouching;
			facing = NULL;
			weapon_offset = NULL;
		}
		else if (context->has_weapon_aim_offset)
		{
			aim_mode = _aim_origin_weapon_offset;
			weapon_offset = &context->aim_offset;
			vector3d_from_points3d(&candidate->position,
				&((s_firing_position_request *)context)->target_aim_origin, &target_direction);
			if (normalize2d(&target_direction.xy) > 0.f)
			{
				target_direction.k = 0.f;
				facing = &target_direction;
			}
			else
			{
				facing = &actor->forward;
			}
		}
		else
		{
			aim_mode = _aim_origin_standing;
			facing = NULL;
			weapon_offset = NULL;
		}

		// The weapon's crouch-at-rest flag overrides the search posture.
		s_character_weapon_settings *weapon_settings =
			(s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
		if (weapon_settings && (weapon_settings->flags_low & k_weapon_crouch_at_rest_flag))
		{
			aim_mode = _aim_origin_crouching;
		}
		point3f aim_origin;
		actor_predict_aim_origin(actor->unit_index, aim_mode, &candidate->position, facing, weapon_offset, &aim_origin);
		if ((short)aim_mode == _aim_origin_crouching && candidate->cover_side == _cover_side_center)
		{
			aim_origin.z -= k_center_cover_aim_drop;
		}

		// Probe beside the source for retreat, for inspection and for cover without the cover flag.
		switch (((s_firing_position_request *)context)->type)
		{
		case _firing_position_search_retreat:
		case _firing_position_search_inspection:
			probe_mode = _sight_probe_offset_source;
			break;
		case _firing_position_search_cover:
			probe_mode = _sight_probe_center;
			if (!(candidate->definition->flags_low & k_firing_position_cover_flag))
			{
				probe_mode = _sight_probe_offset_source;
			}
			break;
		}

		// Retreat and cover distinguish obstructions near the target from other hits.
		bool accepts_any_hit = ((s_firing_position_request *)context)->type != _firing_position_search_cover &&
			((s_firing_position_request *)context)->type != _firing_position_search_retreat;
		short aim_cluster;
		if (candidate->definition->flags_low & k_firing_position_cluster_lookup_flag)
		{
			aim_cluster = structure_find_cluster_above_point(g_loaded_level_section, &aim_origin);
		}
		else
		{
			aim_cluster = candidate->definition->cluster_index;
		}
		candidate->visibility_rating = ai_rate_line_of_sight(aim_cluster, &aim_origin,
			&((s_firing_position_request *)context)->visibility_point,
			context->target_cluster_index,
			context->target_root_index,
			probe_mode, true, actor->vehicle_index != NONE, accepts_any_hit, NULL);
	}
}
