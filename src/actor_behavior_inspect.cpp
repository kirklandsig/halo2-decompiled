// @flags /O2 /arch:SSE /Gr
/* The inspect behavior (_behavior_inspect) sends an actor to a position overlooking its lost target's
   suspected location or to a corner from which it can peek. Start at actor_behavior_inspect_move
   for the position search and actor_behavior_inspect_tick for what happens on arrival.
   A prop reference records what the actor knows about the target. */

#include "base_definitions.h"
#include "actor_behavior.h"
#include "actor_path_movement.h"
#include "props.h"
#include "ai_visibility_probes.h"
#include "actor_shared_records.h"
#include "actor_behavior_inspect.h"
#include "path_node_bindings.h"
#include "actor_path_planning.h"
#include "character_tag_accessors.h"
#include "actor_path_maneuvers.h"
#include "actor_behavior_take_cover.h"
#include "structure_point_cluster.h"
#include "actor_movement_goals.h"
#include "ai.h"
#include "port_differences.h"

enum
{
	k_allow_perches_flag = 1,
	k_default_inspection_distance = 100
};

#define k_inspection_look_ahead_distance 2.0f
#define k_inspection_repeller_weight 2.0f

struct s_inspection_state
{
	bool is_finished;
	bool has_move_goal;
	short look_ahead_delay_ticks;
	real maximum_distance; /* Travel limit for the position search. This file only reads it. Zero selects the search's own limit. */
	byte unknown08[0x0f - 0x08];
	bool has_cover_goal;
	bool has_requested_pose;
	char cover_pose_type;
	byte unknown12[2];
	/* Where the actor peeks and its facing there. Valid only while has_cover_goal is set. */
	s_path_node_position peek_point;
	vector3f peek_facing;
	byte unknown30[sizeof(s_slot) - sizeof(s_slot_header) - 0x30];
};

// The start and evaluate callbacks use the whole slot to match the original's code.
// The other callbacks receive the same slot and work through a pointer to the
// inspection state after its header.
struct s_inspection_slot
{
	s_slot_header header;
	s_inspection_state inspection;
};
CHECK_SIZE(s_inspection_slot, sizeof(s_slot));
CHECK_OFFSET(s_inspection_slot, inspection.peek_point, 0x20);

bool __stdcall actor_behavior_inspect_move(long actor_index, s_slot *slot);

// Gives inspection high priority for a remembered target or one the actor is reacquiring
// if its last known position is unchecked. A target the actor has just lost does not qualify yet.
// A separate investigation point qualifies even after the last known position has been checked.
// Neither qualifies while close approach is enabled.
// @retail 0x1b84a0
short __stdcall actor_behavior_inspect_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->current_target_prop_ref_index != NONE && !actor->is_close_approach_enabled)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->state >= _prop_remembered &&
			(view->search_mode == _search_investigation_point || !prop_is_last_position_checked(node)))
			result = k_actor_priority_high;
	}
	return result;
}

// Start inspection and return true if the actor has a target reference but lacks
// clear visual contact with that target. Otherwise return false.
// @retail 0x1b8540
bool __stdcall actor_behavior_inspect_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE && prop_node_get(actor->current_target_prop_ref_index)->visual_detection_level < _detection_clear)
	{
		s_inspection_slot *state = (s_inspection_slot *)slot;

		state->inspection.is_finished = false;
		state->inspection.has_move_goal = false;
		state->inspection.look_ahead_delay_ticks = 0;
		result = true;
	}
	return result;
}

// Finishes the inspection on arrival, allowing one request to peek first even if the unit refuses it.
// Checking the last sighting can end the search early unless there is a separate investigation point.
// @retail 0x1b89d0
void __stdcall actor_behavior_inspect_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_inspection_state *state = &((s_inspection_slot *)slot)->inspection;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (!view)
		{
			state->is_finished = true;
			return;
		}
		if (state->is_finished)
			return;

		state->is_finished = state->has_move_goal && actor_has_arrived(actor_index);
		if (state->is_finished)
		{
			if (!state->has_cover_goal || !state->cover_pose_type || state->has_requested_pose)
				return;

			actor_request_cover_pose(actor_index, state->cover_pose_type, &state->peek_point, true, &state->peek_facing);
			state->has_requested_pose = true;
			state->is_finished = false;
		}

		if (view->search_mode != _search_last_known_position || !prop_is_last_position_checked(node))
			return;

		actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
		state->is_finished = true;
	}
	else
		state->is_finished = true;
}

// Raises the weapon, sets aim and allows flight boost or half throttle when appropriate.
// Looks toward the target or investigation point unless the actor can look ahead along the path.
// Only an obstruction near the actor counts down the delay before looking ahead. Near the goal,
// the actor keeps watching the search point.
// @retail 0x1b8ae0
void __stdcall actor_behavior_inspect_update_controls(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->current_target_prop_ref_index));
		PORT_LEAVE_IF(!view); // the tick can end the search before the controls run
		s_inspection_state *state = &((s_inspection_slot *)slot)->inspection;

		actor->wants_weapon_raised = true;
		if (view->visibility != _sight_blocked_near_source)
			state->look_ahead_delay_ticks = g_game_time_globals->ticks_per_second;
		else if (state->look_ahead_delay_ticks > 0)
			state->look_ahead_delay_ticks--;

		s_actor_view *current = actor_get(actor_index);
		if (current->has_valid_path && current->route_status == k_route_following &&
			!(actor_get_remaining_path_length(actor_index) < k_inspection_look_ahead_distance) &&
			state->look_ahead_delay_ticks <= 0)
		{
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_path;
		}
		else if (view->search_mode == _search_last_known_position)
		{
			actor->aiming_direction_type = _actor_direction_target;
			actor->aiming_mode = _actor_aim_to_fire;
		}
		else if (view->search_mode == _search_investigation_point)
		{
			point3f point;

			path_point_get_world_position(&view->investigation_destination, &point);
			actor->aiming_direction_type = _actor_direction_point;
			actor->aiming_target.point = point;
			actor->aiming_mode = _actor_aim_to_fire;
		}

		if (actor->is_flying)
			actor->can_flight_boost = true;

		s_character_tracking_settings *character =
			(s_character_tracking_settings *)actor_get_character_tracking_settings(actor_index);

		if (character && (character->low_flags & k_tracking_half_throttle_flag) && actor->alert_state <= k_alert_fast_notice)
			actor->uses_half_throttle = true;
	}
}

// Ends the inspection once its finished flag is set.
// @retail 0x1b8c60
short __stdcall actor_behavior_inspect_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_inspection_slot *state = (s_inspection_slot *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->inspection.is_finished)
		result = g_actor_behavior_result_none;
	return result;
}

long g_actor_behavior_inspect_mask = k_target_search_states;

s_slot_action_handler g_actor_behavior_inspect =
{
	{
		_behavior_inspect, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_inspect_priority, actor_behavior_inspect_evaluate, actor_behavior_inspect_start,
			slot_proc_nothing, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_inspect_move, actor_behavior_inspect_tick, actor_behavior_inspect_update_controls
};
static c_slot_mask_initializer actor_inspect_initialize_mask(g_actor_behavior_inspect.head.mask, g_actor_behavior_inspect_mask);

// Tries to move to a lookout or a corner to peek from and returns true if the actor has a target reference.
// Returns false only if that reference is missing. If the search finds no usable position
// or the actor cannot set a destination, inspection ends and is barred for the rest of this decision.
// The move callback still returns true in those cases.
// @retail 0x1b85a0
bool __stdcall actor_behavior_inspect_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_inspection_state *state = &((s_inspection_slot *)slot)->inspection;
	if (actor->current_target_prop_ref_index == NONE)
		result = false;
	else if (actor->can_update_path)
	{
		byte *crouch_flags;
		bool has_markers;
		s_object_marker markers[k_dynamic_firing_point_limit];
		short marker_types[k_dynamic_firing_point_limit];
		s_firing_position_request request;
		real distance;

		// Only look for nearby cover markers once the actor has reached a firing position.
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
			s_prop_view_fields *view = prop_node_view(node);
			// Only the first byte of the crouch settings is needed to check permission to perch.
			crouch_flags = (byte *)actor_get_character_crouch_settings(actor_index);
			state->has_cover_goal = false;
			state->has_requested_pose = false;
			state->cover_pose_type = _cover_side_none;
			has_markers = false;
			if (!actor->is_awaiting_squad && actor->has_reached_firing_position)
			{
				s_prop_observation_view *node_state = prop_node_observation(node);
				has_markers = actor_collect_object_cover_positions(actor_index, &node_state->position,
					markers, marker_types);
			}

			// An attached point keeps its sector, but its world position determines its current cluster.
			memset(&request, 0, sizeof(request));
			request.type = _firing_position_search_inspection;
			if (view && view->search_mode == _search_investigation_point)
			{
				path_point_get_world_position(&view->investigation_destination, &request.explicit_point);
				short cluster = view->investigation_destination.binding_index == NONE ?
					view->investigation_cluster_index :
					structure_find_cluster_above_point(g_loaded_level_section, &request.explicit_point);
				request.has_explicit_point = true;
				request.explicit_location.point = view->investigation_destination;
				request.explicit_location.sector_index = view->investigation_sector_index;
				request.explicit_cluster_index = cluster;
				distance = path_point_world_distance(&view->investigation_destination, &actor->position);
			}
			else
			{
				request.unused_search_flag = false;
				distance = node->distance;
			}
		}

		// Cap the minimum stand-off distance at the current distance to the search point.
		s_character_tracking_settings const *tracking =
			(s_character_tracking_settings const *)actor_get_character_tracking_settings(actor_index);
		long minimum_distance;
		if (tracking)
		{
			minimum_distance = (long)(tracking->minimum_inspection_distance > distance ? distance :
				tracking->minimum_inspection_distance);
			request.minimum_inspection_distance = minimum_distance;
			request.preferred_inspection_distance = (long)tracking->full_score_distance;
		}
		else
		{
			minimum_distance = 0;
			request.minimum_inspection_distance = 0;
			request.preferred_inspection_distance = k_default_inspection_distance;
		}
		request.repeller_weight = k_inspection_repeller_weight;
		request.uses_target_repeller = true;
		request.repeller_radius = (real)minimum_distance;
		request.allows_traversing_repeller = true;
		request.allows_perches = crouch_flags && (*crouch_flags & k_allow_perches_flag);
		s_object_marker *request_markers = has_markers ? markers : NULL;
		request.cover_markers = request_markers;
		if (state->maximum_distance != 0.0f)
			request.maximum_distance = state->maximum_distance;

		// Prefer the current claim while the actor is on its way there.
		if (actor->has_valid_path && actor_get(actor_index)->route_status != k_route_arrived)
		{
			s_reference actor_reference = actor->claimed_firing_position;
			if (!REFERENCE_EQUAL(actor_reference, g_firing_position_none))
			{
				request.has_preferred_position = true;
				request.preferred_reference = actor_reference;
			}
		}

		// Reject positions without at least partial sight of the search point.
		byte *scratch = ai_scratch_buffer_get();
		s_firing_position_candidate_view entry;
		{
			long displaced_actor_index;
			bool has_valid_search_path;
			s_reference reference = firing_position_search_with_fallback((s_firing_position_search *)&request, actor_index,
				&entry, &displaced_actor_index, scratch, &has_valid_search_path);
			if (REFERENCE_EQUAL(reference, g_firing_position_none) || entry.visibility_rating > _sight_partial)
			{
				state->is_finished = true;
				g_actor_behavior_handler_table[_behavior_inspect]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			}
			else
			{
				s_firing_position_definition_view *location = firing_position_resolve_reference(reference);
				bool pose_available = false;
				bool has_pose_goal = false;

				// With no usable peek, claim the position normally. A usable peek whose route fails
				// rules out the position altogether.
				if (entry.cover_side != _cover_side_none &&
					location->sector_index != NONE &&
					location->sector_index != k_pathfinding_invalid_index)
				{
					has_pose_goal = actor_set_cover_pose_goal(&entry, actor_index, reference,
						request_markers, true, &state->peek_point, &state->peek_facing,
						(signed char *)&state->cover_pose_type, &pose_available);
					if (has_pose_goal)
					{
						state->has_cover_goal = true;
						state->has_requested_pose = false;
					}
					else if (pose_available)
						reference = g_firing_position_none;
				}
				if (!pose_available && !has_pose_goal)
					reference = actor_adopt_firing_position(actor_index, reference, displaced_actor_index, scratch,
						has_valid_search_path, true);
				if (!REFERENCE_EQUAL(reference, g_firing_position_none))
				{
					state->has_move_goal = true;
					actor->can_pass_through = true;
				}
				else
				{
					state->is_finished = true;
					g_actor_behavior_handler_table[_behavior_inspect]->disabled_decision_stamp =
						g_actor_behavior_decision_stamp;
				}
			}
		}

		ai_scratch_buffer_release(scratch);
	}
	return result;
}
