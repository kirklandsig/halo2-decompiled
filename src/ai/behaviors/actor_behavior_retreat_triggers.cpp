// @flags /O2 /arch:SSE /Gr
/* These triggers request retreat because of weapon heat, surprise, pressure, low shields, a close target,
   the loss of a leader or teammate, or a stronger target that pays the actor close attention.
   The simplest request is in actor_behavior_retreat_surprise_trigger. It names the threat
   and sets the line of dialogue to NONE for the usual retreat call. Overheating and the casualty
   check select the group without filling the slot, so it uses the current target and usual line.
   During a retreat one trigger tries to plan a grenade throw and another asks for a rally when retreat
   is blocked. The strength check and grenade trigger follow the handler tables. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "actor_behavior.h"
#include "actor_behavior_retreat.h"
#include "props.h"
#include "slot_handler.h"
#include "actor_behavior_retreat_triggers.h"
#include "actor_behavior_retreat_start.h"
#include "character_tag_accessors.h"
#include "actor_props.h"
#include "vector_magnitudes.h"
#include "random_fraction.h"
#include "actor_grenade_preparation.h"
#include "ai_clump_iterators.h"

enum
{
	k_behavior_type_byte_shift = 3,
	k_behavior_type_byte_bit_mask = 7,
	k_repeated_loss_seconds = 2,
	_dialogue_retreat_outmatched = 0x3e,
	_dialogue_retreat_leader_loss = 0x3f,
	_dialogue_retreat_proximity = 0x40,
	_dialogue_retreat_shield = 0x41
};

// Attention estimates from 0 to 1 how much the enemy minds the actor (prop_update_enemy_attention).
#define k_outmatched_attention 0.8f

short __stdcall actor_behavior_retreat_outmatched_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_grenade_trigger(long actor_index, s_slot *slot);

// Requests a retreat while the actor's weapon is overheated.
// @retail 0x1b4f60
short __stdcall actor_behavior_retreat_overheat_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_get(actor_index)->weapon_status_flags & k_actor_weapon_overheated_flag)
		result = _behavior_retreat_group;
	return result;
}

// Returns the retreat group for a known source of surprise, or NONE.
// The slot records the actor's reference to that source (its prop reference).
// @retail 0x1b4f90
short __stdcall actor_behavior_retreat_surprise_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->surprise_level > 0 && actor->surprise_prop_ref_index != NONE)
	{
		s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

		state->threat_prop_ref_index = actor->surprise_prop_ref_index;
		state->callout_type = NONE;
		state->has_retreat_request = true;
		result = _behavior_retreat_group;
	}
	return result;
}

// Requests retreat from the current target if the smoothed threat reaches the character's threshold
// and the retreat group can run. Otherwise returns NONE.
// The smoothed threat is the danger the actor feels from hits, from enemy fire and from enemies that face it.
// It rises and falls gradually (actor_threat_assessment.cpp).
// The pressure and strength checks read permissions one byte at a time.
// Keep these tests inline because slot_type_enabled reads a whole dword.
PRIVATE __forceinline word actor_retreat_check_pressure(s_slot *slot, long actor_index)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (actor->current_target_prop_ref_index != NONE && character && actor->smoothed_threat >= character->threat_threshold)
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[_behavior_retreat_group];

		if (handler->disabled_decision_stamp == g_actor_behavior_decision_stamp ||
			(handler->mask & g_actor_behavior_state_mask) != g_actor_behavior_state_mask ||
			(((byte *)g_actor_behavior_allowed_types)[(long)_behavior_retreat_group >> (long)k_behavior_type_byte_shift] &
				(1 << ((long)_behavior_retreat_group & k_behavior_type_byte_bit_mask))) == 0)
		{
			return result;
		}

		s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

		state->threat_prop_ref_index = actor->current_target_prop_ref_index;
		state->callout_type = _dialogue_retreat_default;
		state->has_retreat_request = true;
		return _behavior_retreat_group;
	}
	return result;
}

// Requests retreat from the current target if the smoothed threat reaches or exceeds the
// character's threshold and the retreat group can run. Otherwise returns NONE.
// @retail 0x1b50e0
short __stdcall actor_behavior_retreat_pressure_trigger(long actor_index, s_slot *slot)
{
	return (short)actor_retreat_check_pressure(slot, actor_index);
}

// Requests a retreat when the shield is at the character's threshold or below.
// @retail 0x1b5180
short __stdcall actor_behavior_retreat_shield_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (character && character->shield_threshold >= actor->shield_vitality)
	{
		s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

		state->threat_prop_ref_index = actor->current_target_prop_ref_index;
		state->callout_type = _dialogue_retreat_shield;
		state->has_retreat_request = true;
		result = _behavior_retreat_group;
	}
	return result;
}

// Requests a retreat if the target is perceived or just lost and closer than the character allows.
// The actor skips this check when close approach is enabled.
// @retail 0x1b51f0
short __stdcall actor_behavior_retreat_proximity_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (character)
	{
		long prop_ref_index = actor->current_target_prop_ref_index;

		if (prop_ref_index != NONE && !actor->is_close_approach_enabled)
		{
			s_prop_node_view *node = prop_node_get(prop_ref_index);

			if (node->state >= _prop_perceived && node->state <= _prop_just_lost && character->proximity_threshold > node->distance)
			{
				s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

				state->threat_prop_ref_index = prop_ref_index;
				state->callout_type = _dialogue_retreat_proximity;
				state->has_retreat_request = true;
				result = _behavior_retreat_group;
			}
		}
	}
	return result;
}

// Draws a number from 0 to 1 inclusive for the retreat check after a leader dies.
// Force this draw inline to match the original's code.
// The casualty check uses the ordinary inline slot_random.
PRIVATE __forceinline real actor_retreat_random_fraction(void)
{
	s_random_globals *random_globals = g_random_seeds;
	dword *seed = &random_globals->deterministic_seed;
	*seed = k_random_multiplier * *seed + k_random_increment;
	return (real)(*seed >> k_random_result_shift) * k_slot_random_scale;
}

// Decides whether to request retreat after the actor loses its last nearby leader of the required type.
// actor_on_ally_death queues this check when a nearby leader dies. If no leader of that type remains
// in the clump, the group of nearby teammates, the actor draws a random number to decide.
// Without retreat settings it skips the draw and requests retreat.
// @retail 0x1b52a0
short __stdcall actor_behavior_retreat_leader_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_kind_definition *kind = g_actor_types_table[actor->behavior_class];
	short result = _behavior_retreat_group;
	long next_index = clump_get_by_index(actor->clump_index)->first_actor_index;

	s_actor_view *other;
	long other_index;
	while ((other = clump_step_to_next_member(next_index, other_index)) != NULL)
	{
		if (other->behavior_class == kind->leader_type)
		{
			result = g_actor_behavior_result_none;
			goto done;
		}
	}

	// No such leader is left. This test always passes.
	if (result != g_actor_behavior_result_none)
	{
		s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

		bool accepted = true;
		if (character)
			accepted = character->leader_loss_chance > actor_retreat_random_fraction();
		if (accepted)
		{
			s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

			state->threat_prop_ref_index = actor->current_target_prop_ref_index;
			state->callout_type = _dialogue_retreat_leader_loss;
			state->has_retreat_request = true;
		}
		else
			result = g_actor_behavior_result_none;
	}
done:
	return result;
}

// Draws a random number to decide whether to request retreat after a teammate of the same type dies.
// actor_on_ally_death queues this check for a nearby death. A second check within two seconds uses
// the repeated loss chance. The test also counts from the initial NONE tick, so the first check
// can qualify early in the game. Without settings the chance is 1, so only a draw of exactly 1 fails.
// @retail 0x1b53a0
short __stdcall actor_behavior_retreat_casualty_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = _behavior_retreat_group;

	// The result still names the retreat group here, so this test always passes.
	if (result != g_actor_behavior_result_none)
	{
		real chance = 1.0f;
		s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

		if (character)
		{
			if (g_game_time_globals->game_time - actor->last_casualty_time <
				k_repeated_loss_seconds * g_game_time_globals->ticks_per_second)
				chance = character->repeated_loss_chance;
			else
				chance = character->peer_loss_chance;
		}
		if (!(chance > slot_random()))
			result = g_actor_behavior_result_none;
	}
	actor->last_casualty_time = g_game_time_globals->game_time;
	return result;
}

// Requests a rally and blocks further retreats if retreat still has high priority
// but is disabled for this decision. The block keeps the retreat group out of later
// decisions until a target search starts.
// @retail 0x1b5470
short __stdcall actor_behavior_retreat_rally_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_behavior_retreat_priority(actor_index) >= k_retreat_priority &&
		g_actor_behavior_handler_table[_behavior_retreat]->disabled_decision_stamp == g_actor_behavior_decision_stamp)
	{
		actor_get(actor_index)->is_retreat_blocked = true;
		result = _behavior_rally;
	}
	return result;
}

// A handler's mask names the alert states and movement modes in which its trigger may run. Where it is 0 below, the
// initializer after the handler fills it in at startup from the global before the handler.
long g_actor_behavior_retreat_overheat_trigger_mask = k_combat_on_foot_mask;

s_slot_trigger_handler g_actor_behavior_retreat_overheat =
{
	_behavior_retreat_overheat, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_overheat_trigger
};
static c_slot_mask_initializer actor_retreat_overheat_initialize_mask(
	g_actor_behavior_retreat_overheat.mask, g_actor_behavior_retreat_overheat_trigger_mask);

s_slot_trigger_handler g_actor_behavior_retreat_surprise =
{
	_behavior_retreat_surprise, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_retreat_surprise_trigger
};

long g_actor_behavior_retreat_outmatched_trigger_mask = k_rally_and_retreat_states;

s_slot_trigger_handler g_actor_behavior_retreat_outmatched =
{
	_behavior_retreat_outmatched, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_outmatched_trigger
};
static c_slot_mask_initializer actor_retreat_outmatched_initialize_mask(
	g_actor_behavior_retreat_outmatched.mask, g_actor_behavior_retreat_outmatched_trigger_mask);

long g_actor_behavior_retreat_pressure_trigger_mask = k_rally_and_retreat_states;

s_slot_trigger_handler g_actor_behavior_retreat_pressure =
{
	_behavior_retreat_pressure, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_pressure_trigger
};
static c_slot_mask_initializer actor_retreat_pressure_initialize_mask(
	g_actor_behavior_retreat_pressure.mask, g_actor_behavior_retreat_pressure_trigger_mask);

long g_actor_behavior_retreat_shield_trigger_mask = k_rally_and_retreat_states;

s_slot_trigger_handler g_actor_behavior_retreat_shield =
{
	_behavior_retreat_shield, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_shield_trigger
};
static c_slot_mask_initializer actor_retreat_shield_initialize_mask(
	g_actor_behavior_retreat_shield.mask, g_actor_behavior_retreat_shield_trigger_mask);

long g_actor_behavior_retreat_proximity_trigger_mask = k_rally_and_retreat_states;

s_slot_trigger_handler g_actor_behavior_retreat_proximity =
{
	_behavior_retreat_proximity, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_proximity_trigger
};
static c_slot_mask_initializer actor_retreat_proximity_initialize_mask(
	g_actor_behavior_retreat_proximity.mask, g_actor_behavior_retreat_proximity_trigger_mask);

s_slot_trigger_handler g_actor_behavior_retreat_leader =
{
	_behavior_retreat_leader, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_retreat_leader_trigger
};

s_slot_trigger_handler g_actor_behavior_retreat_casualty =
{
	_behavior_retreat_casualty, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_retreat_casualty_trigger
};

long g_actor_behavior_retreat_rally_trigger_mask = k_rally_and_retreat_states;

s_slot_trigger_handler g_actor_behavior_retreat_rally =
{
	_behavior_retreat_rally, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_rally_trigger
};
static c_slot_mask_initializer actor_retreat_rally_initialize_mask(
	g_actor_behavior_retreat_rally.mask, g_actor_behavior_retreat_rally_trigger_mask);

s_slot_trigger_handler g_actor_behavior_retreat_grenade =
{
	_behavior_retreat_grenade, _slot_trigger, NONE, k_initial_decision_stamp, 0, actor_behavior_retreat_grenade_trigger
};

// Requests retreat if the group can run, the target's strength advantage meets a positive threshold
// and its attention to the actor is at least 0.8.
// @retail 0x1b4fe0
short __stdcall actor_behavior_retreat_outmatched_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->current_target_prop_ref_index));

		if (view)
		{
			s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

			if (character && character->strength_gap_threshold > 0.0f &&
				view->strength_advantage >= character->strength_gap_threshold && view->enemy_attention >= k_outmatched_attention)
			{
				s_slot_handler *handler = g_actor_behavior_handler_table[_behavior_retreat_group];

				if (handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
					(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
					(((byte *)g_actor_behavior_allowed_types)[(long)_behavior_retreat_group >> (long)k_behavior_type_byte_shift] &
						(1 << ((long)_behavior_retreat_group & k_behavior_type_byte_bit_mask))) != 0)
				{
					s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

					state->threat_prop_ref_index = actor->current_target_prop_ref_index;
					state->callout_type = _dialogue_retreat_outmatched;
					state->has_retreat_request = true;
					result = _behavior_retreat_group;
				}
			}
		}
	}

	return result;
}

// Tries to plan a grenade throw during retreat and returns NONE.
// This trigger proposes no change of behavior. The group can still choose another child.
// The group tries this only on its starting tick. The character must have retreat settings
// when the trigger reads the throw chance.
// Aim halfway to the recorded threat or at minimum range, whichever is farther.
// @retail 0x1b54d0
short __stdcall actor_behavior_retreat_grenade_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->threat_prop_ref_index != NONE)
	{
		s_character_grenade_settings *grenade = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
		s_prop_node_view *node = prop_node_get(actor->threat_prop_ref_index);

		if (g_ai_shared_state->grenades_enabled && grenade && grenade->throw_setting != NONE &&
			node->visual_detection_level >= _detection_faint && node->distance > grenade->minimum_distance &&
			actor->grenade_attempt_ticks <= 0 &&
			(actor->last_throw_time == NONE ||
			 (g_game_time_globals->game_time - actor->last_throw_time) * g_game_time_globals->seconds_per_tick >=
				grenade->throw_cooldown_time))
		{
			s_character_retreat_settings *character =
				(s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);
			if (random_draw_fraction(&g_random_seeds->deterministic_seed) < character->grenade_throw_chance &&
				actor->clump_index != NONE)
			{
				// The node and s_prop_ref describe the same prop reference.
				// The lookup stays direct to match the original code.
				s_actor_object_observation *threat = prop_observation_get_from_ref((s_prop_ref *)node);
				vector3f direction;
				vector3d_from_points3d(&actor->position, &threat->position, &direction);
				real distance = vector3f_normalize_get_length(&direction);
				if (distance > 0.0f)
				{
					if (distance > grenade->minimum_distance * 2.0f)
						distance *= 0.5f;
					else
						distance = grenade->minimum_distance;
					s_path_node_position point;
					point.point.x = actor->position.x + direction.i * distance;
					point.point.y = actor->position.y + direction.j * distance;
					point.point.z = actor->position.z + direction.k * distance;
					point.binding_index = NONE;
					actor_plan_grenade_throw(actor_index, &point, NONE, false);
				}
			}
		}
	}
	return g_actor_behavior_result_none;
}
