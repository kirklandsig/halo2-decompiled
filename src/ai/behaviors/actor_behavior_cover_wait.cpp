// @flags /O2 /arch:SSE /Gr
/* Two behaviors. An actor can withdraw to a perch when its target gets too close (_behavior_cover_wait) or give
   covering fire to an ally with the same target (_behavior_support_ally). A perch is a firing position the
   actor can land on.
   Each behavior keeps its state after the header of a slot on the actor's stack.
   Each evaluator also receives candidate_slot_byte, the low byte of the address of a slot
   for a replacement behavior. Both evaluators ignore it.
   Start at actor_behavior_cover_wait_evaluate for the wait
   and actor_behavior_support_ally_priority for the decision to help. */

#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "ai_dialogue_requests.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"

#include "actor_behavior.h"
#include "actor_behavior_cover_wait.h"
#include "actor_behavior_cover_triggers.h"
#include "game_loop.h"
#include "props.h"
#include "path_node_bindings.h"
#include "actor_behavior_command_script.h"
#include "actor_behavior_suppressive_fire.h"
#include "actor_behavior_deploy_weapon.h"
#include "character_tag_accessors.h"
#include "actor_path_movement.h"
#include "actor_path_planning.h"
#include "actor_threat_assessment.h"
#include "unit_actions.h"
#include "game_time_conversion.h"
#include "actor_unit_management.h"
#include "x87_round.h"
#include "ai.h"

enum
{
	k_support_ally_states = 0xffe // Alert states 1 through 9 on foot or driving.
};

#define k_perch_hold_min_seconds 3.0f
#define k_perch_hold_max_seconds 5.0f
#define k_perch_hold_span_seconds 2.0f
#define k_perch_delay_max_seconds 0.5f
#define k_perch_proximity_scale 2.0f
#define k_perch_minimum_distance 5.0f
#define k_perch_preferred_target_distance 10.0f

/* What the wait keeps in its slot: the chosen perch, or g_firing_position_none, and two timers. On the perch the
   actor lets the short delay run out first, then the hold. */
struct s_perch_wait_state
{
	s_reference reference;
	short hold_ticks;
	short initial_delay_ticks;
	byte unknown08[k_slot_local_bytes - 0x08];
};

struct s_perch_wait_slot
{
	s_slot_header header;
	s_perch_wait_state wait;
};

CHECK_SIZE(s_perch_wait_slot, sizeof(s_slot));
CHECK_OFFSET(s_perch_wait_slot, wait, 0xc);

/* What the support keeps in its slot: the ally and the behavior that the ally must keep running. */
struct s_support_ally_slot
{
	s_slot_header header;
	word ally_behavior_type;
	byte unknown0e[2];
	long ally_index;
	byte unknown14[sizeof(s_slot) - 0x14];
};

CHECK_SIZE(s_support_ally_slot, sizeof(s_slot));
CHECK_OFFSET(s_support_ally_slot, ally_index, 0x10);

// Decides whether the wait on a perch goes on. Returns the continue result while the actor waits or changes perches
// and NONE to stop. With no perch the actor clears its goal and continues. At the chosen perch, arrival without the
// perch pose ends the wait. In that pose, a delay of up to half a second precedes a hold of three to five seconds.
// @retail 0x1bf0f0
short __stdcall actor_behavior_cover_wait_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	// This callback reads the state after the header. The others keep the slot base.
	s_perch_wait_state *state = &((s_perch_wait_slot *)slot)->wait;
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_continue;
	if (REFERENCE_EQUAL(state->reference, g_firing_position_none))
	{
		actor_reset_movement_goal(actor_index);
	}
	else if (actor_has_arrived(actor_index))
	{
		if (unit_action_get_pose_mode(actor->unit_index).value == _unit_pose_perch)
		{
			if (state->initial_delay_ticks > 0)
				state->initial_delay_ticks--;
			else if (actor_get_target_threat_level(actor) >= _threat_aimed_fire)
			{
				real hold_seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
					k_perch_hold_min_seconds, k_perch_hold_max_seconds);
				real delay_seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
					0.0f, k_perch_delay_max_seconds);
				// Aimed fire or worse from the current target restarts both timers.
				// The actor records the perch and clears its choice but keeps the claim.
				state->hold_ticks = (short)game_time_seconds_to_ticks(hold_seconds);
				state->initial_delay_ticks = (short)game_time_seconds_to_ticks(delay_seconds);
				actor_remember_firing_position(actor_index, state->reference, false);
				actor_reset_movement_goal(actor_index);
				state->reference = g_firing_position_none;
			}
			else if (--state->hold_ticks <= 0)
			{
				// Expiry bars take_cover and cover_wait for the rest of this decision.
				g_actor_behavior_handler_table[_behavior_take_cover]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				g_actor_behavior_handler_table[_behavior_cover_wait]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				result = g_actor_behavior_result_none;
			}
		}
		else
		{
			result = g_actor_behavior_result_none;
		}
	}
	return result;
}

// Gives the withdrawal to a perch high priority if the actor has cover settings and perceives, or has just lost, a
// target closer than twice the configured proximity distance. Otherwise returns NONE, not zero.
// @retail 0x1bef40
short __stdcall actor_behavior_cover_wait_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_character_cover_thresholds *thresholds = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);
		if (thresholds)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
			if (node->state >= _prop_perceived && node->state <= _prop_just_lost &&
				thresholds->proximity_distance * k_perch_proximity_scale > node->distance)
				result = k_actor_priority_high;
		}
	}
	return result;
}

// Starts the wait and always returns true. The goal, path and perch choice are cleared.
// The initial delay and hold time are drawn separately, just as when changing perches.
// @retail 0x1befd0
bool __stdcall actor_behavior_cover_wait_start(long actor_index, s_slot *slot)
{
	s_perch_wait_slot *state = (s_perch_wait_slot *)slot;
	real hold_sample = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
	real hold_seconds = (real)(k_perch_hold_min_seconds + k_perch_hold_span_seconds * hold_sample);
	real delay_sample = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
	real delay_seconds = k_perch_delay_max_seconds * delay_sample;

	actor_reset_state(actor_index);
	state->wait.reference = g_firing_position_none;

	state->wait.hold_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * hold_seconds);
	state->wait.initial_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * delay_seconds);
	return true;
}

// Chooses a perch if needed and sends the actor there. Returns true if the actor keeps its claim
// after setting the goal or must defer the path update. Returns false if the search finds no perch
// or the goal fails. A displaced teammate is asked to stop and loses its claim even if that request
// fails. If it is moving in forward flight, it gets a point to pass through instead of a stop.
// Travel and target distance earn no bonus below 5 units. At 10 units the travel bonus peaks and the target bonus levels off.
// Only a search with a target point awards the target bonus.
// @retail 0x1bf230
bool __stdcall actor_behavior_cover_wait_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_perch_wait_slot *state = (s_perch_wait_slot *)slot;
	bool result = true;

	// A failed path search or getting stuck on the route can make this mask positive.
	// The actor then drops its chosen perch and looks for another.
	if (!REFERENCE_EQUAL(state->wait.reference, g_firing_position_none) && actor->path_exclusion_mask > 0)
		state->wait.reference = g_firing_position_none;
	if (actor->can_update_path)
	{
		long displaced_actor_index = NONE;

		result = false;
		if (REFERENCE_EQUAL(state->wait.reference, g_firing_position_none))
		{
			byte *scratch = ai_scratch_buffer_get();
			s_firing_position_request request;
			bool has_valid_search_path;

			memset(&request, 0, sizeof(request));
			has_valid_search_path = false;
			request.type = _firing_position_search_reposition;
			request.minimum_travel_distance = k_perch_minimum_distance;
			request.minimum_target_distance = k_perch_minimum_distance;
			request.uses_flight_paths = true;
			request.requires_perch = true;
			request.preferred_target_distance = k_perch_preferred_target_distance;
			state->wait.reference = actor_find_firing_position(actor_index, &request, NULL,
				&displaced_actor_index, scratch, &has_valid_search_path);
			ai_scratch_buffer_release(scratch);
			if (REFERENCE_EQUAL(state->wait.reference, g_firing_position_none))
				goto done;
		}
		// Set the goal without a search path. Any search buffer is already released.
		state->wait.reference = actor_adopt_firing_position(actor_index, state->wait.reference,
			displaced_actor_index, NULL, false, true);
		result = !REFERENCE_EQUAL(state->wait.reference, g_firing_position_none);
	}
done:
	return result;
}

// Requests aim and fire at the target while the actor perceives it or has just lost it.
// The test uses the target's perception state, which can also come from shared awareness.
// @retail 0x1bf360
void __stdcall actor_behavior_cover_wait_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

		if (node->state >= _prop_perceived && node->state <= _prop_just_lost)
		{
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_target;
			actor->wants_to_fire = true;
		}
	}
}

// Forgets the chosen perch when the actor gives up its claim on firing positions. With dynamic_only set, it forgets
// only a dynamic one, created around an object during play. A perch placed in the level then stays in the slot,
// although the claim is gone.
// @retail 0x1bf3d0
void __stdcall actor_behavior_cover_wait_forget(long actor_index, s_slot *slot, bool dynamic_only)
{
	s_perch_wait_slot *state = (s_perch_wait_slot *)slot;

	if (!dynamic_only || (state->wait.reference.block_or_type & k_dynamic_firing_position_flag))
		state->wait.reference = g_firing_position_none;
}

// Tells whether the ally still does what the actor was asked to support. Returns true if the ally's stack contains
// the behavior in any state and both actors target the same object or swarm.
// Each actor has its own reference. The prop index identifies the shared record for its current target.
// @retail 0x1bf3f0
bool actor_ally_shares_target_behavior(long actor_index, long ally_index, short behavior_type)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (ally_index != NONE)
	{
		s_actor_view *ally = actor_get(ally_index);

		if (ally->current_target_prop_ref_index != NONE && actor->current_target_prop_ref_index != NONE &&
			prop_node_get(actor->current_target_prop_ref_index)->prop_index == prop_node_get(ally->current_target_prop_ref_index)->prop_index &&
			actor_behavior_find_level(ally_index, behavior_type) != NONE)
		{
			result = true;
		}
	}
	return result;
}

// Gives support high priority for a shared target if the ally's stack contains the requested
// behavior and suppressive fire qualifies. Sight must be blocked near the target, whose recorded
// position must be less than 3 units from the stored sighting. A joint search can copy that sighting
// from another actor. Support can outlast the obstruction.
// @retail 0x1bf480
short __stdcall actor_behavior_support_ally_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor_behavior_suppressive_fire_priority(actor_index) &&
		actor_ally_shares_target_behavior(actor_index, actor->support_ally_index, actor->support_ally_behavior_type))
		result = k_actor_priority_high;
	return result;
}

// Starts supporting the ally that asked for help. Returns true if the actors share a target and the ally's stack
// contains the behavior to support. Saves the ally and its behavior in the slot, clears the pending ally index, goal
// and path, and requests any specified spoken reply. The queued request keeps its timer.
// @retail 0x1bf4e0
bool __stdcall actor_behavior_support_ally_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor_ally_shares_target_behavior(actor_index, actor->support_ally_index, actor->support_ally_behavior_type))
	{
		s_support_ally_slot *state = (s_support_ally_slot *)slot;
		short dialogue_type;

		state->ally_index = actor->support_ally_index;
		state->ally_behavior_type = actor->support_ally_behavior_type;
		dialogue_type = actor->support_dialogue_type;
		actor->support_ally_index = NONE;
		if (dialogue_type != NONE)
			ai_dialogue_request_actor_line(dialogue_type, actor_index, NULL, actor_get(state->ally_index)->unit_index, NONE);
		actor_reset_movement_goal(actor_index);
		result = true;
	}
	return result;
}

// Decides whether the support goes on. Returns the continue result while the actors share a target and the ally's
// stack contains the saved behavior, or NONE otherwise. The actors can switch targets together.
// @retail 0x1bf590
short __stdcall actor_behavior_support_ally_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_support_ally_slot *state = (s_support_ally_slot *)slot;
	short result = g_actor_behavior_result_none;

	if (actor_ally_shares_target_behavior(actor_index, state->ally_index, state->ally_behavior_type))
		result = g_actor_behavior_result_continue;
	return result;
}

// Sets aim and requests fire while the actor supports an ally. It targets a perceived or just-lost target.
// Otherwise, with a tracking record, it requests fire at sight height above the last seen position,
// even without a clear view.
// The caller must supply an actor with a current target reference.
// @retail 0x1bf5c0
void __stdcall actor_behavior_support_ally_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
	s_prop_observation_view *prop_sighting = prop_node_observation(node);
	s_prop_view_fields *view = prop_node_view(node);
	long weapon_index = actor_find_active_weapon(actor_index);

	if (node->state >= _prop_perceived && node->state <= _prop_just_lost)
	{
		actor->wants_to_fire = true;
		actor->aiming_mode = _actor_aim_to_fire;
		actor->aiming_direction_type = _actor_direction_target;
	}
	else if (view)
	{
		// The sight point's height relative to the target carries over to the stored position.
		s_path_node_position point = view->last_seen_position;
		point3f world_aim_point;

		point.point.z += prop_sighting->sight_point_z - prop_sighting->position.z;
		path_point_get_world_position(&point, &world_aim_point);
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_point;
		actor->aiming_target.point = world_aim_point;
		actor->looking_mode = _actor_look_requested;
		actor->looking_direction_type = _actor_direction_point;
		actor->looking_target.point = world_aim_point;
		actor->unused_look_parameter = NONE;
		actor->wants_to_fire = true;
		actor->ignores_visibility = true;
		actor->has_point_target = true;
		actor->requested_target_position = point;

		// Use the firing pattern blend for this weapon and difficulty.
		if (weapon_index != NONE)
		{
			s_character_weapon_settings *weapon =
				(s_character_weapon_settings *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);

			if (weapon)
			{
				s_combat_ramp *ramp;
				short difficulty_level = g_current_game->game_mode == _game_mode_campaign_level ?
					g_current_game->difficulty : _game_difficulty_normal;

				switch (difficulty_level)
				{
				case _game_difficulty_heroic:
					ramp = &weapon->difficulty[_firing_ramp_heroic];
					break;
				case _game_difficulty_legendary:
					ramp = &weapon->difficulty[_firing_ramp_legendary];
					break;
				default:
					ramp = &weapon->difficulty[_firing_ramp_easy_or_normal];
					break;
				}
				actor->firing_pattern_blend = ramp->final_blend;
			}
		}
	}
}

s_slot_action_handler g_actor_behavior_cover_wait =
{
	{
		_behavior_cover_wait, _slot_action, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
		actor_behavior_cover_wait_priority, actor_behavior_cover_wait_evaluate,
		actor_behavior_cover_wait_start, slot_proc_nothing, NONE, {0},
		0, 0, 0, 0, actor_behavior_cover_wait_forget, 0, 0
	},
	actor_behavior_cover_wait_move, 0, actor_behavior_cover_wait_control
};

// The handler gets this mask at startup, as in the original.
long g_actor_behavior_support_ally_mask = k_support_ally_states;

s_slot_action_handler g_actor_behavior_support_ally =
{
	{
		_behavior_support_ally, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_support_ally_priority, actor_behavior_support_ally_evaluate,
		actor_behavior_support_ally_start, 0, NONE, {0},
		actor_behavior_clear_matching_slot_index, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_support_ally_control
};
static c_slot_mask_initializer actor_support_ally_initialize_mask(
	g_actor_behavior_support_ally.head.mask, g_actor_behavior_support_ally_mask);
