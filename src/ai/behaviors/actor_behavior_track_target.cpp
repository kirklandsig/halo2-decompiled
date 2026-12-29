// @flags /O2 /arch:SSE /Gr
/* To track a target out of sight (_behavior_track_target), the actor heads for its last known position
   or an investigation point. That point is the next place to search, a firing position picked by
   actor_search_choose_next_point in actor_behavior_cover_triggers.cpp. The actor can call out
   after checking the area or giving up on the path.
   Actors in a group (a clump) share a target record called a prop. An actor's prop reference
   can have a tracking view with the search mode and investigation point. The target observation
   supplies the last known path position. Start at actor_behavior_track_target_start near the end,
   then read actor_behavior_track_target_move to see how the actor checks the destination.
   actor_behavior_track_target_trail_aim sets the aim, whether to fire and how fast and how low to move. */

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
	k_tracking_vehicle_exclusion_limit = 3,
	_dialogue_position_checked = 0x2e,
	_dialogue_investigation_checked = 0x30,
	_dialogue_search_start = 0x31,
	_dialogue_investigation_start = 0x36
};

#define k_investigation_distance_squared 4.0f
#define k_search_trace_distance 1.8f
#define k_search_clearance 0.3f
#define k_search_distance_limit_before_clearance 1.5f
#define k_tracking_arrival_radius 0.7f
#define k_tracking_stop_distance_squared 1.0f
#define k_tracking_minimum_aim_seconds 3.0f
#define k_tracking_duration_seconds 3.0f
#define k_tracking_foot_radius 3.0f
#define k_tracking_vehicle_radius 6.0f
#define k_investigation_foot_radius 2.0f
#define k_investigation_vehicle_radius 5.0f

bool __stdcall actor_behavior_track_target_start(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_track_target_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_track_target_trail_aim(long actor_index, s_slot *slot);

// Gives tracking high priority if the actor has a tracking view and remembers the target
// or is reacquiring it. Swarms and actors without a tracking view get zero.
// @retail 0x1b2340
short __stdcall actor_behavior_track_target_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->is_swarm)
		return k_actor_priority_none;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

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
	byte unused_before_tracking_value[8 - 2];
	short unused_tracking_value; // Tracking sets this to zero and never reads it.
	short remaining_ticks;
	short duration_ticks;
	byte unused_slot_tail[k_slot_local_bytes - 0xe];
};
CHECK_SIZE(s_target_tracking_state, sizeof(s_slot) - sizeof(s_slot_header));

struct s_target_tracking_slot
{
	s_slot_header header;
	s_target_tracking_state tracking;
};
CHECK_SIZE(s_target_tracking_slot, sizeof(s_slot));
CHECK_OFFSET(s_target_tracking_slot, tracking, offsetof(s_slot, local_variables));

// Decides whether tracking goes on. Returns NONE when movement finishes or the actor loses its target reference or
// tracking view. Otherwise returns the continue result. Checking the destination or giving up on the path can prompt
// a call if the actor still has both and the clump allows it.
// @retail 0x1b2630
short __stdcall actor_behavior_track_target_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	s_target_tracking_state *state = &((s_target_tracking_slot *)slot)->tracking;
	short result = g_actor_behavior_result_continue;

	if (state->is_finished)
	{
		if (actor->current_target_prop_ref_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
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
	else if (actor->current_target_prop_ref_index == NONE || !prop_node_view(prop_node_get(actor->current_target_prop_ref_index)))
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Alert states 2 to 9, on foot or driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_track_target_mask = k_target_search_states;

s_slot_action_handler g_actor_behavior_track_target =
{
	{
		_behavior_track_target, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_track_target_priority, actor_behavior_track_target_evaluate, actor_behavior_track_target_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_track_target_move, 0, actor_behavior_track_target_trail_aim
};
static c_slot_mask_initializer actor_track_target_initialize_mask(g_actor_behavior_track_target.head.mask, g_actor_behavior_track_target_mask);

// Moves toward the search destination and always returns true, even on failure. The evaluator ends tracking when
// is_finished is set. With a live target reference and tracking view, the actor follows the prop or heads up to 1.2
// units past its last known position (_search_last_known_position), or heads for the investigation point
// (_search_investigation_point).
// Only a path update can change the goal or count a clear view of the investigation point as arrival.
// @retail 0x1b2770
bool __stdcall actor_behavior_track_target_move(long actor_index, s_slot *slot)
{
	s_target_tracking_state *state = &((s_target_tracking_slot *)slot)->tracking;
	s_actor_view *actor = actor_get(actor_index);
	// The second actor_get matches the original's code.
	s_prop_node_view *node = prop_node_get(actor_get(actor_index)->current_target_prop_ref_index);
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
		// Within two units, the actor can stop if it sees its predicted standing aim origin at the investigation point.
		// A living biped on foot uses its eyes. Other units use the head marker or the first node if it is missing.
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
					actor_predict_aim_origin(actor->unit_index, _aim_origin_standing, &point, NULL, NULL, &predicted_aim_origin);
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

		// The actor can learn the last known path position without seeing the target. It searches
		// beyond that point across sectors (patches of navigable ground). If the direction is zero
		// or a sector edge blocks the first 0.3 units, it follows the prop instead.
		search_mode = view->search_mode;
		if (view->search_mode == _search_last_known_position)
		{
			// This reads &((s_prop_tracking_view *)view)->search_direction.
			// The shorter s_prop_view_fields ends before this member at 0x94.
			// Byte addressing keeps the three component calculations separate.
			vector3f *direction = (vector3f *)((byte *)view + (long)offsetof(s_prop_tracking_view, search_direction));
			s_prop_observation_view *observation = prop_node_observation(node);
			s_path_trace_result trace;

			if ((real)sqrt(direction->i * direction->i + direction->j * direction->j + direction->k * direction->k) > 0.0f &&
				(path_trace_sectors(pathfinding_get_current_block(), &observation->path_position.point,
					observation->sector_index, NONE, direction, k_search_trace_distance, NULL, &trace),
					!trace.blocked || trace.distance > k_search_clearance))
			{
				real distance = trace.distance;

				// Even on a clear trace, subtracting 0.3 after the cap limits the advance to 1.2 units.
				if (distance > k_search_distance_limit_before_clearance)
					distance = k_search_distance_limit_before_clearance;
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
				result = actor_set_prop_goal(actor_index, actor->current_target_prop_ref_index, k_tracking_arrival_radius, false);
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

		// A failed goal ends tracking less than one unit from the saved point. For a prop goal this
		// is the observed path position even when a flyer follows the torso. At one unit or more,
		// flyers give up at once. Ground actors can try again. A failed route can advance
		// path_exclusion_mask or reset it to zero. They give up at 32 or more on foot or 3 or more in a vehicle.
		// Giving up also ends a last-known-position search.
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
			// Each low bit of the mask leaves out one saved link, a crossing or special move of an
			// earlier route. The bit after the links forces obstacle avoidance. An actor on foot that
			// can use the obstacle shooting behavior can then plan through destructible objects in the blocking group.
			// A failed path search can jump straight from zero to 32, the last value.
			else if (actor->is_flying || actor->path_exclusion_mask >=
				(actor->vehicle_index == NONE ? k_last_path_exclusion_mask : k_tracking_vehicle_exclusion_limit))
			{
				if (view->search_mode == _search_last_known_position)
					prop_search_finish(actor->current_target_prop_ref_index, _search_unreachable, actor_index);
				state->is_finished = true;
			}
		}
	}
	return true;
}

// Sets the controls of tracking: a raised weapon, the aim, whether to fire and how to move. Without a target reference
// it leaves them alone.
// Moving actors request aim along the path. At rest, the actor needs a tracking view to request
// aim at its current target or at the investigation point.
// Last-known-position mode requests fire at threat level "recently seen" or higher.
// @retail 0x1b2bb0
void __stdcall actor_behavior_track_target_trail_aim(long actor_index, s_slot *slot)
{
	s_target_tracking_state *state = &((s_target_tracking_slot *)slot)->tracking;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->current_target_prop_ref_index));
		s_character_tracking_settings *settings;

		actor->wants_weapon_raised = true;
		// Path aim works even without a tracking view.
		if (actor->is_moving)
		{
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_path;
		}
		// This test should end the aim after three seconds or a third of the duration, whichever
		// is longer. But remaining_ticks never counts down, so the test always passes.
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
		// A remembered target can have a threat level above "remembered".
		if (view && view->search_mode == _search_last_known_position)
			actor->wants_to_fire = actor_get_target_threat_level(actor) >= _threat_recently_seen;
		// Crouching takes precedence over half throttle. The accessor returns an untyped settings block.
		settings = (s_character_tracking_settings *)actor_get_character_tracking_settings(actor_index);
		if (settings)
		{
			if (settings->flags & k_tracking_crouch_flag)
			{
				actor->should_crouch_while_moving = true;
				actor->should_crouch_at_rest = true;
			}
			else if ((settings->flags & k_tracking_half_throttle_flag) && view && actor->alert_state <= k_alert_fast_notice)
			{
				actor->uses_half_throttle = true;
			}
		}
	}
}

// Starts tracking and returns true if the target has a tracking view and one of the squad's firing positions
// lies near the place to search. The caller supplies a live target reference. Ground actors need a valid
// destination sector. Their route to the firing position is not tested, because the last argument of
// squad_has_nearby_firing_position is zero. Flyers need flight access from just above the destination to the
// firing position. A last known position also needs a sector, even for flyers.
// If no firing position qualifies near a last known position, or its sector is missing, the whole search ends.
// At an investigation point, failure ends only this attempt.
// @retail 0x1b23c0
bool __stdcall actor_behavior_track_target_start(long actor_index, s_slot *slot)
{
	// The success result is volatile so it stays on the stack to match the original's code.
	volatile bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_target_tracking_state *state = &((s_target_tracking_slot *)slot)->tracking;
	s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
	s_prop_observation_view *target_observation = prop_node_observation(node);
	s_prop_view_fields *view = prop_node_view(node);
	real duration;
	if (!view)
		goto failed;

	// The aim counters start at three seconds for a last known position. Investigation draws
	// from the character's time range or uses eight seconds. The parent search times out separately.
	if (view->search_mode == _search_last_known_position)
	{
		duration = k_tracking_duration_seconds;
		if (target_observation->sector_index == NONE ||
			!squad_has_nearby_firing_position(actor_index, &target_observation->path_position, target_observation->sector_index,
				actor->vehicle_index != NONE ? k_tracking_vehicle_radius : k_tracking_foot_radius, 0.0f))
		{
			prop_search_finish(actor->current_target_prop_ref_index, _search_unreachable, actor_index);
			goto failed;
		}
	}
	else
	{
		s_character_tracking_settings *settings =
			(s_character_tracking_settings *)actor_get_character_tracking_settings(actor_index);
		duration = settings ? random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
			settings->minimum_time, settings->maximum_time) : k_default_investigation_seconds;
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

	// Dialogue chooses the speaker. Only the last-known-position line uses the shared flag.
	if (clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
	{
		if (view->search_mode == _search_last_known_position)
		{
			// The direct pool lookup matches the original's code.
			s_ai_prop *prop = (s_ai_prop *)(g_props->data + (node->prop_index & k_record_pool_index_mask) * (long)sizeof(s_ai_prop));
			/* The clump suppresses repeat requests once dialogue accepts or queues the line. */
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
