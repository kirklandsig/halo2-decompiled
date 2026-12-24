// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "ai_dialogue_requests.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "path_point_positions.h"
#include "unit_weapon_views.h"

/* slot types 0xa and 0xb */

struct s_slot_0a
{
	s_slot_header header;
	s_reference reference;
	short hold_ticks;
	short initial_delay_ticks;
	byte unknown14[0x40 - 0x14];
};

struct s_slot_0a_data
{
	s_reference reference;
	short hold_ticks;
	short initial_delay_ticks;
	byte unknown08[0x34 - 0x08];
};

struct s_slot_0b
{
	s_slot_header header;
	word ally_behavior_type;
	byte unknown0e[2];
	long ally_index;
	byte unknown14[0x40 - 0x14];
};

short actor_behavior_find_level(long owner_index, short type);
short __stdcall actor_behavior_suppress_priority(long actor_index);

short __stdcall actor_behavior_cover_wait_priority(long actor_index);
short __stdcall actor_behavior_cover_wait_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_cover_wait_move(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_support_ally_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_object(long actor_index, s_slot *slot, long index);
void __stdcall actor_behavior_support_ally_control(long actor_index, s_slot *slot);

/* the block of the actor's character tag actor_get_character_cover_settings returns */
struct s_character_cover_thresholds
{
	byte unknown00[0x2c];
	real proximity_distance;
};

void *actor_get_character_cover_settings(long actor_index);
void actor_reset_movement_goal(long index);
bool actor_has_arrived(long index);

short actor_get_target_threat_level(s_actor_view *actor);
/* a unit action state, returned by value through the caller's temporary */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);
long game_time_seconds_to_ticks(real seconds);

// Waits at the position, picks another when the target spots the actor, and ends after 3 to 5 seconds.
// @retail 0x1bf0f0
short __stdcall actor_behavior_cover_wait_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_0a_data *state = (s_slot_0a_data *)slot->local_variables;
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_continue;
	if (REFERENCE_EQUAL(state->reference, g_firing_position_none))
	{
		actor_reset_movement_goal(actor_index);
	}
	else if (actor_has_arrived(actor_index))
	{
		if (unit_action_get_pose_mode(actor->unit_index).value == 5)
		{
			if (state->initial_delay_ticks > 0)
				state->initial_delay_ticks--;
			else if (actor_get_target_threat_level(actor) >= 10)
			{
				real delay = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 3.0f, 5.0f);
				real wait = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 0.0f, 0.5f);
				state->hold_ticks = (short)game_time_seconds_to_ticks(delay);
				state->initial_delay_ticks = (short)game_time_seconds_to_ticks(wait);
				actor_remember_firing_position(actor_index, state->reference, false);
				actor_reset_movement_goal(actor_index);
				state->reference = g_firing_position_none;
			}
			else if (--state->hold_ticks <= 0)
			{
				g_actor_behavior_handler_table[0x2b]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
				g_actor_behavior_handler_table[0xa]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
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

// Returns the priority for withdrawing when a visible target is too close to the actor.
// @retail 0x1bef40
short __stdcall actor_behavior_cover_wait_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (node->state >= 1 && node->state <= 2 && character->proximity_distance * 2.0f > node->distance)
				result = 3;
		}
	}
	return result;
}

static __forceinline long real_to_long(real value);

/* resets the actor, then waits a random 3 to 5 seconds and up to half a second */
// @retail 0x1befd0
bool __stdcall actor_behavior_cover_wait_start(long actor_index, s_slot *slot)
{
	s_slot_0a *state = (s_slot_0a *)slot;
	real sample = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
	real delay = (real)(3.0f + 2.0f * sample);
	real sample2 = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
	real wait = 0.5f * sample2;

	actor_reset_state(actor_index);
	state->reference = g_firing_position_none;

	state->hold_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * delay);
	state->initial_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * wait);
	return true;
}

// Chooses a position to wait at, when there is none yet, and moves the actor there.
// @retail 0x1bf230
bool __stdcall actor_behavior_cover_wait_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_0a *state = (s_slot_0a *)slot;
	bool result = true;

	if (!REFERENCE_EQUAL(state->reference, g_firing_position_none) && actor->path_exclusion_mask > 0)
		state->reference = g_firing_position_none;
	if (actor->can_update_path)
	{
		long other_index = NONE;

		result = false;
		if (REFERENCE_EQUAL(state->reference, g_firing_position_none))
		{
			byte *scratch = ai_scratch_buffer_get();
			s_firing_position_request request;
			bool unknown;

			memset(&request, 0, sizeof(request));
			unknown = false;
			request.type = 7;
			request.minimum_travel_distance = 5.0f;
			request.minimum_target_distance = 5.0f;
			request.uses_flight_paths = true;
			request.requires_perch = true;
			request.preferred_target_distance = 10.0f;
			state->reference = actor_find_firing_position(actor_index, &request, 0, &other_index, scratch, &unknown);
			ai_scratch_buffer_release(scratch);
			if (REFERENCE_EQUAL(state->reference, g_firing_position_none))
				goto done;
		}
		state->reference = actor_adopt_firing_position(actor_index, state->reference, other_index, NULL, false, true);
		result = !REFERENCE_EQUAL(state->reference, g_firing_position_none);
	}
done:
	return result;
}

// Makes the actor look at its target and allows fire while it can be seen.
// @retail 0x1bf360
void __stdcall actor_behavior_cover_wait_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);

		if (node->state >= 1 && node->state <= 2)
		{
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 2;
			actor->wants_to_fire = true;
		}
	}
}

// Forgets the chosen position when positions are cleared: always, or only when it is a temporary one.
// @retail 0x1bf3d0
void __stdcall actor_behavior_cover_wait_forget(long actor_index, s_slot *slot, bool active)
{
	s_slot_0a *state = (s_slot_0a *)slot;

	if (!active || (state->reference.block_or_type & 0x8000))
		state->reference = g_firing_position_none;
}

// Tells whether the other actor still runs the given behavior against the same target.
// @retail 0x1bf3f0
bool actor_ally_shares_target_behavior(long actor_index, long other_index, short type)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (other_index != NONE)
	{
		s_actor_view *other = actor_get(other_index);

		if (other->prop_index != NONE && actor->prop_index != NONE &&
			prop_node_get(actor->prop_index)->prop_index == prop_node_get(other->prop_index)->prop_index &&
			actor_behavior_find_level(other_index, type) != NONE)
		{
			result = true;
		}
	}
	return result;
}

// Returns the priority for supporting an ally that asked for it while the target hides nearby.
// @retail 0x1bf480
short __stdcall actor_behavior_support_ally_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor_behavior_suppress_priority(actor_index) && actor_ally_shares_target_behavior(actor_index, actor->support_ally_index, actor->support_behavior_type))
		result = 3;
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
		s_slot_0b *state = (s_slot_0b *)slot;
		short type;

		state->ally_index = actor->support_ally_index;
		state->ally_behavior_type = actor->support_behavior_type;
		type = actor->support_dialogue_type;
		actor->support_ally_index = NONE;
		if (type != NONE)
			ai_dialogue_request_actor_line(type, actor_index, NULL, actor_get(state->ally_index)->unit_index, NONE);
		actor_reset_movement_goal(actor_index);
		result = true;
	}
	return result;
}

// Goes on for as long as the ally keeps up its behavior against the same target.
// @retail 0x1bf590
short __stdcall actor_behavior_support_ally_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_0b *state = (s_slot_0b *)slot;
	short result = g_actor_behavior_result_none;

	if (actor_ally_shares_target_behavior(actor_index, state->ally_index, state->ally_behavior_type))
		result = g_actor_behavior_result_continue;
	return result;
}

/* how the actor's character uses its weapon, by difficulty */
struct s_weapon_difficulty_entry_0b
{
	long unknown0;
	long final_blend;
	long unknown8;
};

struct s_character_weapon_0b
{
	byte unknown00[0x98];
	s_weapon_difficulty_entry_0b difficulty[3];
};

/* aims the actor at its prop: held props are only approached */
// @retail 0x1bf5c0
void __stdcall actor_behavior_support_ally_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->prop_index);
	s_prop_state_view *s_actor_object_observation = prop_node_state(node);
	s_prop_view_fields *view = prop_node_view(node);
	long weapon_index = actor_find_active_weapon(actor_index);

	if (node->state >= 1 && node->state <= 2)
	{
		actor->wants_to_fire = true;
		actor->aiming_mode = 4;
		actor->aiming_direction_type = 2;
	}
	else if (view)
	{
		s_path_node_position point = view->last_seen_position;
		point3f position;

		point.point.z += s_actor_object_observation->sight_point_z - s_actor_object_observation->position.z;
		path_point_get_world_position(&point, &position);
		actor->aiming_mode = 3;
		actor->aiming_direction_type = 3;
		actor->aiming_target.point = position;
		actor->looking_mode = 2;
		actor->looking_direction_type = 3;
		actor->looking_target.point = position;
		actor->unknown444 = NONE;
		actor->wants_to_fire = true;
		actor->ignores_visibility = true;
		actor->has_point_target = true;
		actor->unknown490_point = point;
		if (weapon_index != NONE)
		{
			s_character_weapon_0b *weapon = (s_character_weapon_0b *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);

			if (weapon)
			{
				s_weapon_difficulty_entry_0b *entry;
				short local_0 = g_current_game_options->state == 1 ? g_current_game_options->difficulty : 1;

				switch (local_0)
				{
				case 2:
					entry = &weapon->difficulty[1];
					break;
				case 3:
					entry = &weapon->difficulty[2];
					break;
				default:
					entry = &weapon->difficulty[0];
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
		0xa, 2, 0x7ff, -2, 0,
		actor_behavior_cover_wait_priority, actor_behavior_cover_wait_evaluate, actor_behavior_cover_wait_start, slot_proc_nothing, NONE, {0},
		0, 0, 0, 0, actor_behavior_cover_wait_forget, 0, 0
	},
	(t_slot_proc)actor_behavior_cover_wait_move, 0, actor_behavior_cover_wait_control
};

long g_actor_behavior_support_ally_mask = 0xffe;

// retail sets mask at start-up from the constant at g_actor_behavior_support_ally_mask
s_slot_handler_2 g_actor_behavior_support_ally =
{
	{
		0xb, 2, 0, -2, 0,
		actor_behavior_support_ally_priority, actor_behavior_support_ally_evaluate, actor_behavior_support_ally_start, 0, NONE, {0},
		actor_behavior_release_object, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_support_ally_control
};
static c_slot_mask_initializer actor_support_ally_initialize_mask(g_actor_behavior_support_ally.head.mask, g_actor_behavior_support_ally_mask);
