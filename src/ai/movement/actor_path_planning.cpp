// @flags /O2 /Ob1 /arch:SSE /Gr

// Plans an actor's ground or flight path to its movement goal and records arrival or failure.
// Start at actor_plan_path, at the end.
// A ground route crosses sectors (patches of walkable ground). A point bound to a node
// moves with the object that owns the node.
// For movement relative to the actor's facing, see actor_get_local_movement_direction.

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "actor_path_planning.h"
#include "unit_requests.h"
#include "unit_record.h"
#include "props.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_path_movement.h"
#include "firing_position_ownership.h"
#include "actor_shared_records.h"
#include "actor_path_settings.h"
#include "actor_threat_assessment.h"
#include <math.h>
#include "path_node_bindings.h"
#include "character_tag_accessors.h"
#include "path.h"
#include "vector_magnitudes.h"
#include "vector_basis_and_quaternion.h"
#include "unit_actions.h"
#include "ai_path_locations.h"
#include "actor_path_maneuvers.h"
#include "ai.h"
#include "object_queries.h"
#include "actor_flight_paths.h"

enum
{
	_route_sectors = 0,
	_route_flight = 1,
	_route_direct_perch = 2,
	_perch_variant_0 = 0,
	k_no_avoidance_cache = 0,
	k_no_biped_physics = 0
};

#define k_firing_position_arrival_margin 0.2
#define k_arrival_recheck_scale 3.0f
#define k_normal_link_penalty 5.0f
#define k_threatened_link_penalty 1.0f
#define k_hazard_avoidance_weight 10.0f

#define OWNER_STATE(index) ((s_behavior_actor_view *)(g_actors->data + ((index) & k_record_pool_index_mask) * sizeof(s_behavior_actor_view)))

// Checks whether the actor has a path, including one just completed.
// @retail 0x1f8640
byte actor_has_valid_route(long actor_index)
{
	return OWNER_STATE(actor_index)->has_valid_path;
}

// Checks whether the actor is following a valid path. A pause in movement still counts.
// @retail 0x1f8660
bool actor_is_following_path(long actor_index)
{
	bool result = false;
	s_behavior_actor_view *actor = OWNER_STATE(actor_index);
	byte has_path = actor->has_valid_path;
	if (has_path && actor->route_status == k_route_following)
		result = true;
	return result;
}

// Clears the movement goal, path status, obstacle target and saved link exclusions.
// @retail 0x1f86a0
void actor_reset_movement_goal(long actor_index)
{
	s_behavior_actor_view *actor = OWNER_STATE(actor_index);
	actor->has_valid_path = 0;
	actor->blocking_object_index = NONE;
	actor->obstacle_action = NONE;
	actor->path_exclusion_mask = 0;
	actor->saved_link_count = 0;
	actor->goal_type = _goal_none;
	actor->route_status = k_route_none;
}

// Checks whether the actor has arrived at its movement goal, regardless of path validity.
// It is inline to match the original, where actor_behavior_cover_wait_evaluate contains it.
// @retail 0x1f86f0
inline bool actor_has_arrived(long actor_index)
{
	return OWNER_STATE(actor_index)->route_status == k_route_arrived;
}

// Checks whether the last attempt to reach the movement goal failed.
// @retail 0x1f8720
bool actor_has_failed_to_arrive(long actor_index)
{
	return OWNER_STATE(actor_index)->route_status == k_route_failed;
}

// Counts a failed route attempt, discards the path and marks the move as failed.
// @retail 0x1f8750
void actor_record_path_failure(long actor_index)
{
	s_behavior_actor_view *actor = OWNER_STATE(actor_index);
	actor->path_failure_count++;
	actor->has_valid_path = 0;
	actor->route_status = k_route_failed;
}

// Marks the actor as arrived and checks whether it has reached its firing position.
// With allow_flight_landing, a flying biped also asks its unit to perch or land where the goal requires it.
// Arrival becomes a path failure if the required perch or landing target is missing or the unit rejects the request.
// @retail 0x1f8780
void actor_on_path_arrival(long actor_index, bool allow_flight_landing)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	long physics_mode = k_no_biped_physics;

	actor->has_valid_path = true;
	actor->route_status = k_route_arrived;

	// A firing position in the squad's areas counts as reached within the arrival radius plus a margin.
	// A cover goal is a point goal, so it counts on arrival without this distance test.
	if (!actor->has_reached_firing_position)
	{
		short goal = actor->goal_type;

		if ((goal == _goal_firing_position || goal == _goal_perch || goal == _goal_direct_firing_position) &&
			squad_has_firing_position(actor_index, actor->firing_position_reference, false))
		{
			real radius = actor_get_arrival_radius(actor_index);

			s_path_node_position *firing_spot =
				&firing_position_resolve_reference(actor->firing_position_reference)->point;
			if (path_point_world_distance(firing_spot, &actor->position) <= radius + k_firing_position_arrival_margin)
				actor->has_reached_firing_position = true;
		}
		else if (actor->is_cover_goal)
		{
			actor->has_reached_firing_position = true;
		}
	}

	// Only flying bipeds need an action to finish the approach.
	if (allow_flight_landing)
	{
		s_object_header_view *header = &((s_object_header_view *)g_object_headers->data)[actor->unit_index & k_object_pool_index_mask];

		if (header->type == _object_kind_biped)
			physics_mode = ((s_biped_record *)header->object)->physics_mode;
		switch (physics_mode)
		{
		case _biped_physics_flying:
		{
			s_unit_request request;

			if (actor->goal_type == _goal_perch)
			{
				request.type = _unit_request_perch_pose;
				request.perch_pose.animation_variant = _perch_variant_0;
				if (!firing_position_get_perch_target(actor->firing_position_reference,
					&request.perch_pose.point, &request.perch_pose.facing))
					goto request_failed;
			}
			else if (actor->goal_type == _goal_firing_position)
			{
				s_actor_creation_definition *general_settings = character_general_settings_get(actor->character_index);

				if (!general_settings || (general_settings->flags & k_character_flying_flag) ||
					!(firing_position_resolve_reference(actor->firing_position_reference)->flags & k_firing_position_standing_flag))
				{
					break;
				}
				request.type = _unit_request_land;
				if (!firing_position_get_landing_target(actor->firing_position_reference,
					&request.positioned_pose.point, &request.positioned_pose.facing))
					goto request_failed;
				// Land along the actor's current heading instead of the up vector from the landing helper.
				request.positioned_pose.facing = actor->forward;
			}
			else
			{
				break;
			}

			// A rejected request and a missing target both turn arrival into a path failure.
			if (unit_request_dispatch(actor->unit_index, &request))
			{
				actor->has_reached_firing_position = true;
				break;
			}
request_failed:
			{
				actor->has_valid_path = false;
				actor->route_status = k_route_failed;
			}
			break;
		}
		}
	}
}

/* The barrier pragmas around this function match the original's code. */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Returns the length of the path that is left, from the actor through the remaining points, or 0 when the
// actor is not on its way.
// @retail 0x1f8940
real actor_get_remaining_path_length(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	real length = 0.0f;

	if (actor->has_valid_path && actor->route_status == k_route_following)
	{
		// Accumulate world distances even when adjacent points use different frames.
		real total = 0.0f;
		// The second actor lookup keeps the original code for the first segment.
		point3f previous = actor_moving_get(actor_index)->position;
		short step = actor->path_index;

		if (step < actor->path_count)
		{
			do
			{
				s_actor_path_point *point = &actor->path[step];
				point3f position;

				if (point->node.binding_index == NONE ||
					!path_node_point_to_world(point->node.binding_index, &point->node.point, &position))
				{
					position = point->node.point;
				}
				vector3f offset;
				offset.i = previous.x - position.x;
				offset.j = previous.y - position.y;
				offset.k = previous.z - position.z;
				real squared = offset.k * offset.k + offset.i * offset.i;
				squared += offset.j * offset.j;
				total += (real)sqrt(squared);
				previous = position;
				step++;
			}
			while (step < actor->path_count);
			length = total;
		}
	}

	return length;
}
#pragma function(_ReadWriteBarrier)

// Set the starting point and sector for a path search.
// This inline copy avoids a call under /Ob1.
static inline void path_source_set_point(s_path_source *source, s_path_node_position const *point, long start_sector_index)
{
	source->has_point = true;
	source->point = *point;
	source->start_sector_index = start_sector_index;
}

// Sets the starting point, clearance radius and link penalty for the actor's path search.
// Drivers use the vehicle as the path source and take its clearance radius when set.
// Under threat, an alert actor pays less for jumps, vertical links, climbs and perches.
// @retail 0x1f90f0
void actor_initialize_path_source(long actor_index, s_path_source *source)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	real radius = ((s_path_radius_block *)character_movement_settings_get(actor->character_index))->radius;
	long object_index = actor->unit_index;
	real link_penalty;

	if (actor->is_driver)
	{
		s_character_vehicle_entry *vehicle_settings;

		vehicle_settings = actor_get_character_vehicle_entry(actor_index, moving_object_get(actor->vehicle_index)->tag_index);
		object_index = actor->vehicle_index;
		if (vehicle_settings && vehicle_settings->clearance_radius > 0.0f)
			radius = vehicle_settings->clearance_radius;
	}

	if (actor->alert_state >= k_alert_fast_notice && actor->threat_level >= _threat_position_checked)
		link_penalty = k_threatened_link_penalty;
	else
		link_penalty = k_normal_link_penalty;

	path_source_initialize(source, radius, actor->can_cross_broken_surfaces, object_index, link_penalty);

	// Flyers start at their world position. Ground routes start in a sector.
	if (actor->is_flying)
	{
		s_path_node_position point;

		point.point = actor->position;
		point.binding_index = NONE;
		path_source_set_point(source, &point, NONE);
	}
	else
	{
		actor_update_path_location(actor_index);
		path_source_set_point(source, &actor->path_location, actor->sector_index);
	}
}

// Express the movement vector relative to forward and normalize the result.
// A planar frame discards the vertical component.
// @retail 0x1f8510
void __stdcall actor_get_local_movement_direction(bool full_frame, vector3f const *vector, vector3f const *forward, vector3f *direction_out)
{
	if (full_frame)
	{
		vector3f left;
		vector3f up;
		vector3f normalized_forward;

		axes_from_forward_and_up(forward, g_real_math_up3d, &normalized_forward, &left, &up);
		direction_out->i = dot3f(forward, vector);
		direction_out->j = dot3f(vector, &left);
		direction_out->k = dot3f(vector, &up);
		vector3f_normalize_get_length(direction_out);
	}
	else
	{
		vector3f left;

		left.i = 0.0f - forward->j;
		left.j = forward->i;
		direction_out->i = vector->i * forward->i + forward->j * vector->j;
		direction_out->j = vector->i * left.i + left.j * vector->j;
		direction_out->k = 0.0f;
		vector3f_normalize_get_length(direction_out);
	}
}

// Turn the actor's goal into a destination: a point, its sector and the radius for stopping short.
// Return true if the planner can proceed to the route checks.
// Direct goals and flying perches select a flight route.
// A character without perch movement keeps its previous destination for a perch goal.
static __forceinline bool actor_resolve_goal_destination(long actor_index, s_actor_view *actor, short *route_mode, bool *use_flight_route)
{
	switch (actor->goal_type)
	{
	case _goal_point:
		actor->destination = actor->goal_target;
		actor->destination_sector_index = actor->goal_sector_index;
		actor->destination_radius = 0.0f;
		break;
	case _goal_direct_point:
		actor->destination = actor->goal_target;
		actor->destination_sector_index = NONE;
		actor->destination_radius = 0.0f;
		*use_flight_route = true;
		break;
	case _goal_firing_position:
	{
		s_firing_position_definition_view *target = firing_position_resolve_reference(actor->firing_position_reference);
		if (!target)
			return false;
		actor->destination = target->point;
		actor->destination_sector_index = target->sector_index;
		actor->destination_radius = 0.0f;
		break;
	}
	case _goal_direct_firing_position:
	{
		s_firing_position_definition_view *target = firing_position_resolve_reference(actor->firing_position_reference);
		if (!target)
			return false;
		actor->destination = target->point;
		actor->destination_sector_index = NONE;
		actor->destination_radius = 0.0f;
		*use_flight_route = true;
		break;
	}
	case _goal_perch:
	{
		s_firing_position_definition_view *target = firing_position_resolve_reference(actor->firing_position_reference);
		if (!target)
			return false;
		s_character_movement_view *movement = (s_character_movement_view *)character_movement_settings_get(actor->character_index);
		if (!movement)
			return false;
		// Without perch movement the previous destination stays in effect.
		if (movement->flags & k_movement_perch_flag)
		{
			actor->destination = target->point;
			actor->destination_sector_index = target->sector_index;
			actor->destination_radius = 0.0f;
			if (movement->flags & k_movement_flight_flag)
				*use_flight_route = true;
			else if (*route_mode == _route_sectors && actor_can_approach_perch_directly(actor_index, actor->firing_position_reference))
				*route_mode = _route_direct_perch;
		}
		break;
	}
	case _goal_prop:
	{
		// A prop is an object or swarm the actor knows about.
		long prop_ref_index = actor->goal_prop_ref_index;
		s_prop_node_view *node = prop_node_get(prop_ref_index);
		prop_update_path_location(prop_ref_index);
		// prop_node_observation returns the behavior view of the same observation.
		s_actor_object_observation *state = (s_actor_object_observation *)prop_node_observation(node);
		// Flight needs the torso from the full observation. Sector routes use the path location.
		if (*route_mode == _route_flight)
		{
			actor->destination.point = state->torso_marker_point;
			actor->destination.binding_index = NONE;
		}
		else
			actor->destination = state->path_position;
		actor->destination_sector_index = state->sector_index;
		actor->destination_radius = actor->prop_radius;
		break;
	}
	default:
		return false;
	}
	return true;
}

// Plan a path to the actor's goal and return true for a usable route or when no move is needed.
// Pass zero for a fresh search or the address of an s_path_search_state.
// A sector route uses the results of a completed search. A flight route uses only its flight point cache.
// Passengers give up their goals and return false.
// @retail 0x1f8a70
bool __stdcall actor_plan_path(long actor_index, long existing_search)
{
	bool result;
	if (actor_get(actor_index)->is_passenger)
	{
		result = false;
		actor_reset_movement_goal(actor_index);
	}
	else
	{
		s_actor_view *actor = actor_get(actor_index);

		// Stopping and confirming an earlier arrival need no new path.
		if (actor->should_stop_moving)
			result = true;
		else if (actor->route_status == k_route_arrived &&
			actor_has_reached_destination(actor_index, actor_get_arrival_radius(actor_index) * k_arrival_recheck_scale))
		{
			actor_on_path_arrival(actor_index, false);
			result = true;
		}
		else if (actor->goal_type == _goal_none || actor->goal_type == _goal_hold_position)
		{
			actor_reset_movement_goal(actor_index);
			result = true;
		}
		else
		{
			bool route_found;

			// The flight flag selects between sector and flight routes.
			short route_mode = actor->is_flying != 0;
			{
				/* A perched unit that can take off switches to flight. */
				if (unit_action_get_pose_mode(actor->unit_index).value == _unit_pose_perch)
				{
					s_actor_creation_definition *general_settings = character_general_settings_get(actor->character_index);
					s_character_movement_view *movement = (s_character_movement_view *)character_movement_settings_get(actor->character_index);
					if (general_settings && !(general_settings->flags & k_character_flying_flag) && movement && (movement->flags & k_movement_flight_flag))
						route_mode = _route_flight;
				}
			}

			// Discard the old path and obstacle before resolving the new goal.
			{
				s_actor_view *reset = actor_get(actor_index);
				reset->has_valid_path = false;
				reset->blocking_object_index = NONE;
				reset->obstacle_action = NONE;
			}
			actor->route_status = k_route_none;
			actor->has_reached_waypoint = false;
			s_path_search_state *search = (s_path_search_state *)existing_search;
			bool use_flight_route = false;
			if (!actor_resolve_goal_destination(actor_index, actor, &route_mode, &use_flight_route))
			{
				route_found = false;
			}
			else
			{
				// A ground route needs a sector unless a radius lets it stop short.
				if (use_flight_route)
					route_mode = _route_flight;
				long route = route_mode;
				bool can_build_route;
				if (route != _route_sectors)
					can_build_route = route > _route_sectors && route <= _route_direct_perch;
				else if (actor->destination_radius != 0.0f)
					can_build_route = true;
				else
					can_build_route = actor->destination_sector_index != NONE;
				if (!can_build_route)
				{
					route_found = false;
				}
				else
				{
					// All three builders write the route starting at has_valid_path.
					switch (route)
					{
					case _route_direct_perch:
						// A clear approach needs only the final perch step.
						route_found = actor_build_direct_perch_path(actor_index, actor->firing_position_reference,
							(s_actor_route_view *)&actor->has_valid_path);
						break;
					case _route_flight:
					{
						// Pass the firing position or target root to the flight search.
						s_reference detour_firing_position = g_firing_position_none;
						long ignored_target_index = NONE;
						if (actor->goal_type == _goal_firing_position || actor->goal_type == _goal_direct_firing_position ||
							actor->goal_type == _goal_perch)
							detour_firing_position = actor->firing_position_reference;
						else if (actor->goal_type == _goal_prop)
							ignored_target_index = object_get_root(prop_node_get(actor->goal_prop_ref_index)->object_index);

						// An explicit target takes precedence over the tracked object.
						if (actor->target_object_index != NONE)
							ignored_target_index = actor->target_object_index;
						point3f position;
						if (actor->vehicle_index != NONE)
							ai_object_get_position(actor->vehicle_index, &position);
						else
							ai_object_get_position(actor->unit_index, &position);
						s_flight_point_list *cache = search ? &search->flight_point_cache : NULL;
						route_found = path_build_flight_route((s_actor_flight_request *)&actor->goal_type, actor_index,
							&position, &actor->destination, detour_firing_position, cache,
							ignored_target_index, (s_flight_path_result *)&actor->has_valid_path);
						break;
					}
					case _route_sectors:
						// An existing sector search only needs the destination and final route.
						if (search)
						{
							path_set_destination(search, &actor->destination, actor->destination_sector_index,
								actor->destination_radius);
							route_found = path_finalize_actor_route(actor_index, search, (s_path_result_view *)&actor->has_valid_path);
						}
						else
						{
							s_path_source source;
							s_path_settings settings;
							route_found = false;
							actor_initialize_path_source(actor_index, &source);

							// Ignore the target object and steer around unattached hazards.
							if (actor->target_object_index != NONE)
								source.ignored_object_index = actor->target_object_index;
							if (actor->hazard_type > _hazard_none && !actor->is_hazard_attached)
								path_source_set_repeller(&source, &actor->hazard_position, actor->hazard_radius,
									actor->hazard_object_index, k_hazard_avoidance_weight, true);

							// Run a fresh search and retain its link exclusions on failure.
							actor_build_path_settings(actor_index, &settings);
							byte *buffer = ai_scratch_buffer_get();
							s_path_search_state *state = (s_path_search_state *)buffer;
							// The actor's s_path_link_exclusions starts at the exclusion mask.
							path_search_initialize(state, (s_path_link_exclusions *)&actor->path_exclusion_mask,
								&settings, &source, k_no_avoidance_cache);
							path_set_destination(state, &actor->destination, actor->destination_sector_index,
								actor->destination_radius);

							// If the search succeeds but finalizing fails on an obstructed firing position, add the
							// position to the actor's history of recent ones. Position searches flag the positions in
							// that history.
							if (path_search_run(buffer))
							{
								route_found = path_finalize_actor_route(actor_index, state, (s_path_result_view *)&actor->has_valid_path);
								if (!route_found && actor->is_goal_obstructed[0] && actor->goal_type == _goal_firing_position)
									actor_remember_firing_position(actor_index, actor->firing_position_reference, false);
							}
							else
								*(s_path_link_exclusions *)&actor->path_exclusion_mask = state->link_exclusions;
							ai_scratch_buffer_release(buffer);
						}
						break;
					default:
						route_found = false;
						break;
					}
					actor->has_attempted_path_search = true;
				}
			}

			// A usable route clears the count of consecutive nonempty ground searches for firing positions
			// that measure no approach shorter than FLT_MAX while the actor is on the ground.
			// The actor must have no sector or a successful search with fewer than eight nodes.
			if (route_found)
			{
				actor->route_status = k_route_following;
				actor->isolated_search_count = 0;
			}
			else
				actor_record_path_failure(actor_index);
			result = route_found;
		}
	}
	return result;
}

