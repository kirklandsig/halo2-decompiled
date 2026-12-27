// @flags /O2 /arch:SSE /Gr
/* An actor can withdraw to a perch when its target gets too close or support an ally
   fighting the same target. Each behavior keeps its state in a slot.
   The evaluators ignore the low byte of the proposed slot address.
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
	_firing_position_search_reposition = 7,
	k_support_ally_states = 0xffe // Alert states 1 through 9 on foot or driving.
};

#define k_perch_hold_min_seconds 3.0f
#define k_perch_hold_max_seconds 5.0f
#define k_perch_hold_span_seconds 2.0f
#define k_perch_delay_max_seconds 0.5f
#define k_perch_proximity_scale 2.0f
#define k_perch_minimum_distance 5.0f
#define k_perch_preferred_target_distance 10.0f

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

// Returns continue while waiting or changing perches and NONE to stop. Arriving outside the perch
// pose ends the wait. In that pose the actor waits up to half a second before checking for threats.
// At aimed fire or worse, the actor records the perch in its history, clears its movement goal
// and forgets which perch to use. It draws both timers again. The firing position claim stays in place.
// Otherwise the hold counts down for three to five seconds. Expiry bars take_cover and cover_wait
// for the rest of this decision.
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
				state->hold_ticks = (short)game_time_seconds_to_ticks(hold_seconds);
				state->initial_delay_ticks = (short)game_time_seconds_to_ticks(delay_seconds);
				actor_remember_firing_position(actor_index, state->reference, false);
				actor_reset_movement_goal(actor_index);
				state->reference = g_firing_position_none;
			}
			else if (--state->hold_ticks <= 0)
			{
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

// Gives waiting at a perch high priority for a perceived or just-lost target within twice the character's
// usual proximity distance. Returns NONE rather than zero when the target does not qualify.
// @retail 0x1bef40
short __stdcall actor_behavior_cover_wait_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_ref_index != NONE)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_ref_index);

			if (node->state >= _prop_perceived && node->state <= _prop_just_lost &&
				character->proximity_distance * k_perch_proximity_scale > node->distance)
				result = k_actor_priority_high;
		}
	}
	return result;
}

// Start the wait and always return true. Reset movement, clear the chosen perch
// and set the initial delay and the time to wait there.
// Draw the two times separately, just as when changing perches.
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

// Choose a perch if needed and return true if the actor keeps its claim
// after setting the movement goal or if the path update must wait.
// Stop any teammate displaced from the perch.
// Travel and target distance earn no bonus below 5 units.
// The travel bonus peaks at 10 units. The target distance bonus stays at its maximum from 10 units on.
// @retail 0x1bf230
bool __stdcall actor_behavior_cover_wait_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_perch_wait_slot *state = (s_perch_wait_slot *)slot;
	bool result = true;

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
		// The search buffer has been released, so start movement without reusing its path.
		state->wait.reference = actor_adopt_firing_position(actor_index, state->wait.reference,
			displaced_actor_index, NULL, false, true);
		result = !REFERENCE_EQUAL(state->wait.reference, g_firing_position_none);
	}
done:
	return result;
}

// Request aim and fire while the actor perceives the target or has just lost it.
// The test uses the target's perception state, which can also come from shared awareness.
// @retail 0x1bf360
void __stdcall actor_behavior_cover_wait_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);

		if (node->state >= _prop_perceived && node->state <= _prop_just_lost)
		{
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_target;
			actor->wants_to_fire = true;
		}
	}
}

// Forgets the chosen perch when firing position claims are released. A partial release drops only dynamic perches.
// @retail 0x1bf3d0
void __stdcall actor_behavior_cover_wait_forget(long actor_index, s_slot *slot, bool dynamic_only)
{
	s_perch_wait_slot *state = (s_perch_wait_slot *)slot;

	if (!dynamic_only || (state->wait.reference.block_or_type & k_dynamic_firing_position_flag))
		state->wait.reference = g_firing_position_none;
}

// Tells whether the ally still runs the given behavior against the same target.
// Each actor has its own prop reference, so the test compares the shared record for the object or swarm.
// @retail 0x1bf3f0
bool actor_ally_shares_target_behavior(long actor_index, long other_index, short type)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (other_index != NONE)
	{
		s_actor_view *other = actor_get(other_index);

		if (other->prop_ref_index != NONE && actor->prop_ref_index != NONE &&
			prop_node_get(actor->prop_ref_index)->prop_index == prop_node_get(other->prop_ref_index)->prop_index &&
			actor_behavior_find_level(other_index, type) != NONE)
		{
			result = true;
		}
	}
	return result;
}

// Gives support high priority if the ally still runs the requested behavior against the same target
// and the target passes the priority test for suppressive fire.
// The line of sight must be blocked near the target. The target's recorded position must be less
// than 3 units from where the actor last saw it. Support can continue after the target comes back into view.
// @retail 0x1bf480
short __stdcall actor_behavior_support_ally_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor_behavior_suppress_priority(actor_index) &&
		actor_ally_shares_target_behavior(actor_index, actor->support_ally_index, actor->support_behavior_type))
		result = k_actor_priority_high;
	return result;
}

// Accept the support request and return true if the ally still runs the requested
// behavior against the same target. Save the ally and its behavior, clear the request,
// ask for a spoken answer if one is specified and stop the actor's movement.
// @retail 0x1bf4e0
bool __stdcall actor_behavior_support_ally_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor_ally_shares_target_behavior(actor_index, actor->support_ally_index, actor->support_behavior_type))
	{
		s_support_ally_slot *state = (s_support_ally_slot *)slot;
		short dialogue_type;

		state->ally_index = actor->support_ally_index;
		state->ally_behavior_type = actor->support_behavior_type;
		dialogue_type = actor->support_dialogue_type;
		actor->support_ally_index = NONE;
		if (dialogue_type != NONE)
			ai_dialogue_request_actor_line(dialogue_type, actor_index, NULL, actor_get(state->ally_index)->unit_index, NONE);
		actor_reset_movement_goal(actor_index);
		result = true;
	}
	return result;
}

// Returns continue while the ally keeps up its behavior against the same target, or NONE when it stops.
// @retail 0x1bf590
short __stdcall actor_behavior_support_ally_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_support_ally_slot *state = (s_support_ally_slot *)slot;
	short result = g_actor_behavior_result_none;

	if (actor_ally_shares_target_behavior(actor_index, state->ally_index, state->ally_behavior_type))
		result = g_actor_behavior_result_continue;
	return result;
}

// Fire directly while the target is perceived or just lost. After that,
// if the actor still has a tracking record for the target, fire at sight
// height over its last seen position even without a clear view.
// @retail 0x1bf5c0
void __stdcall actor_behavior_support_ally_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
	s_prop_state_view *prop_state = prop_node_state(node);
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
		s_path_node_position point = view->last_seen_position;
		point3f world_aim_point;

		point.point.z += prop_state->sight_point_z - prop_state->position.z;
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
				s_combat_ramp *entry;
				short difficulty_level = g_current_game->game_type == _game_state_campaign ?
					g_current_game->difficulty : _game_difficulty_normal;

				switch (difficulty_level)
				{
				case _game_difficulty_heroic:
					entry = &weapon->difficulty[_firing_ramp_heroic];
					break;
				case _game_difficulty_legendary:
					entry = &weapon->difficulty[_firing_ramp_legendary];
					break;
				default:
					entry = &weapon->difficulty[_firing_ramp_easy_or_normal];
					break;
				}
				actor->firing_pattern_blend = entry->final_blend;
			}
		}
	}
}

s_slot_action_handler g_actor_behavior_cover_wait =
{
	{
		_behavior_cover_wait, _slot_with_callbacks, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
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
		_behavior_support_ally, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_support_ally_priority, actor_behavior_support_ally_evaluate,
		actor_behavior_support_ally_start, 0, NONE, {0},
		actor_behavior_clear_matching_slot_index, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_support_ally_control
};
static c_slot_mask_initializer actor_support_ally_initialize_mask(
	g_actor_behavior_support_ally.head.mask, g_actor_behavior_support_ally_mask);
