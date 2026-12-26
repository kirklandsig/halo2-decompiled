// @flags /O2 /arch:SSE /Gr
/* Two behaviors of an actor with a target: withdrawing to a perch from a target that is too close, and
   waiting there (0xa), and supporting an ally who works against the same target (0xb). */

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
#include "vocalization_selection.h"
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
	k_support_ally_states = 0xffe, // Alert states 1 through 9 on foot or driving.
	_weapon_blend_easy_or_normal = 0,
	_weapon_blend_heroic = 1,
	_weapon_blend_legendary = 2,
	k_weapon_blend_count = 3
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
	byte unknown08[0x34 - 0x08];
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
	byte unknown14[0x40 - 0x14];
};

CHECK_SIZE(s_support_ally_slot, sizeof(s_slot));
CHECK_OFFSET(s_support_ally_slot, ally_index, 0x10);

/* A unit's pose mode, returned by value as a struct to match the original's code. */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state)
	{
	}
};

// Arrival outside pose mode 5 ends the wait. In that pose, after a delay of up to half a second, threat
// level 10 or higher makes the actor give up the perch and redraw both timers. Otherwise the 3 to 5 second
// hold counts down. Expiry bars cover (0x2b) and this behavior for the rest of the decision.
// @retail 0x1bf0f0
short __stdcall actor_behavior_cover_wait_evaluate(long actor_index, s_slot *slot, bool active)
{
	// This callback reads the state after the header. The others keep the slot base.
	s_perch_wait_state *state = (s_perch_wait_state *)slot->local_variables;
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

// A perceived or just-lost target qualifies within twice the character's usual proximity distance.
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

// Draw the hold and the initial delay separately, just as when changing perches.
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

// Choose a perch if needed and move there. Travel and target distance earn no bonus below 5 units.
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

// Requests aim and fire while the target is seen or still in the grace period after loss of sight.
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

// A partial release drops only dynamic perches.
// @retail 0x1bf3d0
void __stdcall actor_behavior_cover_wait_forget(long actor_index, s_slot *slot, bool dynamic_only)
{
	s_perch_wait_slot *state = (s_perch_wait_slot *)slot;

	if (!dynamic_only || (state->wait.reference.block_or_type & k_dynamic_firing_position_flag))
		state->wait.reference = g_firing_position_none;
}

// Each actor has its own prop reference. Compare the underlying prop and check the ally's behavior stack.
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

// Starting support requires a target suitable for suppression. Once started, support can continue
// after the target comes back into view.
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

// Notes the ally and its behavior, has the actor answer it, and stops its movement.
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

// Goes on for as long as the ally keeps up its behavior against the same target.
// @retail 0x1bf590
short __stdcall actor_behavior_support_ally_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_support_ally_slot *state = (s_support_ally_slot *)slot;
	short result = g_actor_behavior_result_none;

	if (actor_ally_shares_target_behavior(actor_index, state->ally_index, state->ally_behavior_type))
		result = g_actor_behavior_result_continue;
	return result;
}

// actor_firing_update reads these three words as a ramp of reals. Support
// copies the final blend as a word. Easy and normal share the first ramp.
struct s_weapon_blend_entry
{
	long initial_blend_bits;
	long final_blend;
	long duration_seconds_bits;
};

struct s_support_weapon_settings
{
	byte unknown00[0x98];
	s_weapon_blend_entry difficulty[k_weapon_blend_count];
};
CHECK_SIZE(s_weapon_blend_entry, 0xc);
CHECK_OFFSET(s_support_weapon_settings, difficulty, 0x98);

// Fire directly while the target is perceived or just lost. After that,
// aim at sight height over its last known position.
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
		actor->looking_mode = k_behavior_look_requested;
		actor->looking_direction_type = _actor_direction_point;
		actor->looking_target.point = world_aim_point;
		actor->unknown444 = NONE;
		actor->wants_to_fire = true;
		actor->ignores_visibility = true;
		actor->has_point_target = true;
		actor->requested_target_position = point;

		// Use the firing pattern blend for this weapon and difficulty.
		if (weapon_index != NONE)
		{
			s_support_weapon_settings *weapon =
				(s_support_weapon_settings *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);

			if (weapon)
			{
				s_weapon_blend_entry *entry;
				short difficulty_level = g_current_game->game_type == _game_state_campaign ?
					g_current_game->difficulty : _game_difficulty_normal;

				switch (difficulty_level)
				{
				case _game_difficulty_heroic:
					entry = &weapon->difficulty[_weapon_blend_heroic];
					break;
				case _game_difficulty_legendary:
					entry = &weapon->difficulty[_weapon_blend_legendary];
					break;
				default:
					entry = &weapon->difficulty[_weapon_blend_easy_or_normal];
					break;
				}
				actor->firing_pattern_blend = entry->final_blend;
			}
		}
	}
}

s_slot_handler_2 g_actor_behavior_cover_wait =
{
	{
		_behavior_cover_wait, _slot_with_callbacks, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
		actor_behavior_cover_wait_priority, actor_behavior_cover_wait_evaluate,
		actor_behavior_cover_wait_start, slot_proc_nothing, NONE, {0},
		0, 0, 0, 0, actor_behavior_cover_wait_forget, 0, 0
	},
	(t_slot_proc)actor_behavior_cover_wait_move, 0, actor_behavior_cover_wait_control
};

// The handler gets this mask at startup, as in the original.
long g_actor_behavior_support_ally_mask = k_support_ally_states;

s_slot_handler_2 g_actor_behavior_support_ally =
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
