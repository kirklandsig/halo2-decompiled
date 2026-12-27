// @flags /O2 /arch:SSE /Gr
/* To track a target out of sight (behavior 0x24), the actor heads for its last known position
   or a point chosen for investigation. It can call out after checking the area or abandoning the path.
   Actors in a group (a clump) share a record of the target called a prop.
   Each actor has its own prop reference. Its tracking view holds the search mode and destination.
   Start at actor_behavior_tracking_start near the end to see which destinations qualify.
   Then read actor_behavior_tracking_move to see how the actor checks them. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "actor_behavior.h"
#include "props.h"
#include "path_sector_traces.h"

#include "actor_behavior_track_target.h"
#include "x87_round.h"
#include "path_node_bindings.h"
#include "ai_clumps.h"
#include "actor_props.h"
#include "character_tag_accessors.h"
#include "actor_threat_assessment.h"
#include "ai_visibility_probes.h"
#include "actor_unit_management.h"
#include "structure_point_cluster.h"
#include "actor_path_planning.h"
#include "actor_movement_goals.h"
#include "pathfinding_surfaces.h"
#include "firing_position_search.h"
#include "actor_path_movement.h"
#include "firing_position_ownership.h"
#include "value_limits.h"

enum
{
	k_tracking_crouch_flag = 1,
	k_tracking_half_throttle_flag = 2,
	k_tracking_foot_exclusion_limit = 32,
	k_tracking_vehicle_exclusion_limit = 3,
	_aim_origin_head = 1,
	_search_unreachable = 3,
	_dialogue_position_checked = 0x2e,
	_dialogue_investigation_checked = 0x30,
	_dialogue_search_start = 0x31,
	_dialogue_investigation_start = 0x36
};

#define k_investigation_distance_squared 4.0f
#define k_search_trace_distance 1.8f
#define k_search_clearance 0.3f
#define k_search_advance_limit 1.5f
#define k_tracking_arrival_radius 0.7f
#define k_tracking_stop_distance_squared 1.0f
#define k_tracking_minimum_aim_seconds 3.0f
#define k_tracking_duration_seconds 3.0f
#define k_default_investigation_seconds 8.0f
#define k_tracking_foot_radius 3.0f
#define k_tracking_vehicle_radius 6.0f
#define k_investigation_foot_radius 2.0f
#define k_investigation_vehicle_radius 5.0f

bool __stdcall actor_behavior_tracking_start(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_tracking_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_tracking_trail_aim(long actor_index, s_slot *slot);

// Gives tracking priority 3 if the actor has a tracking view and remembers the target
// or is reacquiring it. Swarms and actors without a tracking view get zero.
// @retail 0x1b2340
short __stdcall actor_behavior_tracking_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->is_swarm)
		return k_actor_priority_none;

	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);

		if (prop_node_view(node) && node->state >= _prop_remembered)
			result = k_actor_priority_high;
	}
	return result;
}

/* What the behavior keeps in its slot, after the slot header. */
struct s_target_tracking_state
{
	bool is_finished;
	bool unused_tracking_flag; // Tracking clears this flag and never reads it.
	byte unknown02[8 - 2];
	short unused_tracking_value; // Tracking sets this to zero and never reads it.
	short remaining_ticks;
	short duration_ticks;
	byte unknown0e[k_slot_local_bytes - 0xe];
};
CHECK_SIZE(s_target_tracking_state, sizeof(s_slot) - sizeof(s_slot_header));

struct s_target_tracking_slot
{
	s_slot_header header;
	s_target_tracking_state tracking;
};
CHECK_SIZE(s_target_tracking_slot, sizeof(s_slot));
CHECK_OFFSET(s_target_tracking_slot, tracking, offsetof(s_slot, local_variables));

// Ends tracking when the actor checks the destination, gives up on the path or loses the target
// reference or tracking view. Checking the destination and giving up can both prompt a call
// if the actor's clump, a group of nearby teammates, allows one.
// @retail 0x1b2630
short __stdcall actor_behavior_tracking_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	s_target_tracking_state *state = &((s_target_tracking_slot *)slot)->tracking;
	short result = g_actor_behavior_result_continue;

	if (state->is_finished)
	{
		if (actor->prop_ref_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
			s_prop_view_fields *view = prop_node_view(node);

			if (view && clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
			{
				if (view->search_mode == _search_last_known_position)
					ai_dialogue_request_actor_line(_dialogue_position_checked, actor_index, NULL, node->object_index, NONE);
				else
					ai_dialogue_request_actor_line(_dialogue_investigation_checked, actor_index, NULL, node->object_index, NONE);
			}
		}
		result = g_actor_behavior_result_none;
	}
	else if (actor->prop_ref_index == NONE || !prop_node_view(prop_node_get(actor->prop_ref_index)))
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Alert states 2 to 9, on foot or driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_tracking_mask = k_target_search_states;

s_slot_action_handler g_actor_behavior_track_target =
{
	{
		_behavior_track_target, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_tracking_priority, actor_behavior_tracking_evaluate, actor_behavior_tracking_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_tracking_move, 0, actor_behavior_tracking_trail_aim
};
static c_slot_mask_initializer actor_track_target_initialize_mask(g_actor_behavior_track_target.head.mask, g_actor_behavior_tracking_mask);

// Directs the actor toward the search destination and always returns true, even if it gives up
// on the path. It sets is_finished to tell the evaluator when to end tracking.
// The actor moves up to 1.2 units past the last known position (mode 0) or to the investigation
// point (mode 1). Arrival or a clear view of the investigation point within two units ends tracking.
// @retail 0x1b2770
bool __stdcall actor_behavior_tracking_move(long actor_index, s_slot *slot)
{
	s_target_tracking_state *state = &((s_target_tracking_slot *)slot)->tracking;
	s_actor_view *actor = actor_get(actor_index);
	// The second actor_get matches the original's code.
	s_prop_node_view *node = prop_node_get(actor_get(actor_index)->prop_ref_index);
	s_prop_view_fields *view = prop_node_view(node);
	s_path_node_position target;
	short search_mode;
	bool result;

	if (actor->route_status == k_route_arrived)
	{
		state->is_finished = true;
		return true;
	}
	if (actor->can_update_path)
	{
		state->is_finished = false;
		// A clear view from nearby counts as checking the investigation point.
		if (view->search_mode == _search_investigation_point)
		{
			if (path_point_world_distance_squared(&view->investigation_destination, &actor->position) > k_investigation_distance_squared)
			{
				state->is_finished = false;
			}
			else
			{
				if (actor_has_arrived(actor_index))
				{
					state->is_finished = true;
				}
				else
				{
					point3f point;
					point3f predicted_aim_origin;
					short cluster;
					long probe_mode = _sight_probe_center;

					path_point_get_world_position(&view->investigation_destination, &point);
					actor_predict_aim_origin(actor->unit_index, _aim_origin_head, &point, NULL, NULL, &predicted_aim_origin);
					cluster = view->investigation_destination.binding_index == NONE ?
						view->investigation_cluster_index : structure_find_cluster_above_point(g_loaded_level_section, &point);
					state->is_finished = ai_rate_line_of_sight(actor->object_location.cluster_index,
						&actor->head_position, &predicted_aim_origin, cluster, NONE, probe_mode, false,
						actor->vehicle_index != NONE, true, NULL) == _sight_clear;
				}
				if (state->is_finished)
				{
					actor_hold_position(actor_index);
					return true;
				}
			}
		}
		// In last-known-position mode, follow the search direction beyond the observation's path
		// position. The actor can learn that position without seeing the target.
		search_mode = view->search_mode;
		if (view->search_mode == _search_last_known_position)
		{
			// This reads &((s_prop_tracking_view *)view)->search_direction.
			// The shorter s_prop_view_fields ends before this member at 0x94.
			// Byte addressing keeps the three component calculations separate.
			vector3f *direction = (vector3f *)((byte *)view + (long)offsetof(s_prop_tracking_view, search_direction));
			s_prop_state_view *observation = prop_node_state(node);
			s_path_trace_result trace;

			if ((real)sqrt(direction->i * direction->i + direction->j * direction->j + direction->k * direction->k) > 0.0f &&
				(path_trace_sectors(pathfinding_get_current_block(), &observation->path_position.point,
					observation->sector_index, NONE, direction, k_search_trace_distance, NULL, &trace),
					!trace.blocked || trace.distance > k_search_clearance))
			{
				real distance = trace.distance;

				// Advance at most 1.2 units from the recorded path position, leaving 0.3 units
				// clear of a blocking sector edge.
				if (distance > k_search_advance_limit)
					distance = k_search_advance_limit;
				distance -= k_search_clearance;
				point3f const *origin = &observation->path_position.point;
				target.point.x = direction->i * distance + origin->x;
				target.point.y = direction->j * distance + origin->y;
				target.point.z = direction->k * distance + origin->z;
				target.binding_index = observation->path_position.binding_index;
				result = actor_set_point_goal(actor_index, &target, trace.sector_index, NONE, false);
			}
			else
			{
				result = actor_set_prop_goal(actor_index, actor->prop_ref_index, k_tracking_arrival_radius, false);
				target = observation->path_position;
			}
			actor->arrival_radius_override = k_tracking_arrival_radius;
		}
		else if (search_mode == _search_investigation_point)
		{
			actor_claim_firing_position(actor_index, g_firing_position_none);
			result = actor_set_point_goal(actor_index, &view->investigation_destination, view->investigation_sector_index, NONE, false);
			target = view->investigation_destination;
		}
		else
		{
			actor_hold_position(actor_index);
			result = true;
		}
		// A failed path ends tracking within one unit of the goal or if the actor flies.
		// Otherwise the actor can retry with different routes. Each bit in the path
		// exclusion mask can rule out a saved link. The movement code advances the mask
		// on retries. Tracking gives up when its value reaches 32 on foot or 3 in a vehicle.
		if (!result)
		{
			point3f point;
			vector3f offset;

			path_point_get_world_position(&target, &point);
			vector3d_from_points3d(&point, &actor->position, &offset);
			if ((offset.j * offset.j + offset.k * offset.k) + offset.i * offset.i < k_tracking_stop_distance_squared)
			{
				actor_hold_position(actor_index);
				state->is_finished = true;
			}
			else if (actor->is_flying || actor->path_exclusion_mask >= (actor->vehicle_index == NONE ? k_tracking_foot_exclusion_limit : k_tracking_vehicle_exclusion_limit))
			{
				if (view->search_mode == _search_last_known_position)
					prop_search_finish(actor->prop_ref_index, _search_unreachable, actor_index);
				state->is_finished = true;
			}
		}
	}
	return true;
}

// Aims along the path while moving. At rest the actor aims at the target or investigation point.
// The two tick counts used to limit this aim start equal and neither changes in this behavior.
// In last-known-position mode, the actor requests fire at threat level "recently seen" or higher.
// @retail 0x1b2bb0
void __stdcall actor_behavior_tracking_trail_aim(long actor_index, s_slot *slot)
{
	s_target_tracking_state *state = &((s_target_tracking_slot *)slot)->tracking;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_ref_index));
		s_character_tracking_settings *character;

		actor->wants_weapon_raised = true;
		// While moving, aim along the path toward the search area.
		if (actor->is_moving)
		{
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_path;
		}
		// At rest, both timers stay equal so aim never expires.
		else if (state->duration_ticks - state->remaining_ticks <
			MAX(state->duration_ticks / 3, real_to_long((real)g_game_time_globals->ticks_per_second * k_tracking_minimum_aim_seconds)))
		{
			if (view)
			{
				if (view->search_mode == _search_last_known_position)
				{
					actor->aiming_mode = _actor_aim_while_moving;
					actor->aiming_direction_type = _actor_direction_target;
				}
				else
				{
					point3f point;

					path_point_get_world_position(&view->investigation_destination, &point);
					actor->aiming_mode = _actor_aim_while_moving;
					actor->aiming_direction_type = _actor_direction_point;
					actor->aiming_target.point = point;
				}
			}
		}
		// A mere memory of the target cannot prompt fire.
		if (view && view->search_mode == _search_last_known_position)
			actor->wants_to_fire = actor_get_target_threat_level(actor) >= _threat_recently_seen;
		// Crouching takes precedence over half throttle.
		character = (s_character_tracking_settings *)actor_get_character_tracking_settings(actor_index);
		if (character)
		{
			if (character->flags & k_tracking_crouch_flag)
			{
				actor->should_crouch_while_moving = true;
				actor->should_crouch_at_rest = true;
			}
			else if ((character->flags & k_tracking_half_throttle_flag) && view && actor->alert_state <= k_alert_fast_notice)
			{
				actor->uses_half_throttle = true;
			}
		}
	}
}

// Starts tracking and returns true if the actor has a tracking record and a nearby squad firing
// position passes the access test. Ground actors need a valid sector at the destination.
// Flyers need a clear flight path from just above the destination to the firing position.
// At the last known position, a missing sector or a failed access test ends the whole search.
// At an investigation point, a failed access test ends only this attempt.
// Tracking starts with three seconds for the last known position. For an investigation point it
// uses the character's search duration or eight seconds by default.
// @retail 0x1b23c0
bool __stdcall actor_behavior_tracking_start(long actor_index, s_slot *slot)
{
	// The success result is volatile so it stays on the stack to match the original's code.
	volatile bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_target_tracking_state *state = &((s_target_tracking_slot *)slot)->tracking;
	s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
	s_prop_state_view *target_observation = prop_node_state(node);
	s_prop_view_fields *view = prop_node_view(node);
	real duration;
	if (!view)
		goto failed;
	if (view->search_mode == _search_last_known_position)
	{
		duration = k_tracking_duration_seconds;
		if (target_observation->sector_index == NONE ||
			!squad_has_nearby_firing_position(actor_index, &target_observation->path_position, target_observation->sector_index,
				actor->vehicle_index != NONE ? k_tracking_vehicle_radius : k_tracking_foot_radius, 0.0f))
		{
			prop_search_finish(actor->prop_ref_index, _search_unreachable, actor_index);
			goto failed;
		}
	}
	else
	{
		s_character_tracking_settings *character =
			(s_character_tracking_settings *)actor_get_character_tracking_settings(actor_index);
		duration = character ? random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
			character->minimum_time, character->maximum_time) : k_default_investigation_seconds;
		if (!squad_has_nearby_firing_position(actor_index, &view->investigation_destination, view->investigation_sector_index,
			actor->vehicle_index == NONE ? k_investigation_foot_radius : k_investigation_vehicle_radius, 0.0f))
			goto failed;
	}
	long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * duration);
	// As in the original, tracking never decrements remaining_ticks, so elapsed aim time stays zero.
	state->remaining_ticks = (short)ticks;
	state->duration_ticks = (short)ticks;
	state->unused_tracking_value = 0;
	state->is_finished = false;
	state->unused_tracking_flag = false;
	if (clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
	{
		if (view->search_mode == _search_last_known_position)
		{
			s_ai_prop *prop = (s_ai_prop *)(g_props->data + (node->prop_index & k_record_pool_index_mask) * (long)sizeof(s_ai_prop));
			/* The clump shares this flag so only one actor announces the start of the search. */
			if (!prop->was_search_start_announced)
				prop->was_search_start_announced = ai_dialogue_request_actor_line(
					_dialogue_search_start, actor_index, NULL, node->object_index, NONE);
		}
		else
			ai_dialogue_request_actor_line(_dialogue_investigation_start, actor_index, NULL, node->object_index, NONE);
	}
	actor_reset_movement_goal(actor_index);
	return result;
failed:
	return false;
}
