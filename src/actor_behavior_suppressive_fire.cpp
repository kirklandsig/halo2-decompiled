// @flags /O2 /arch:SSE /Gr
/* The suppressive fire behavior (type 0x1e): the actor fires at the place where it last saw a target that is
   now behind cover. */

#include "base_definitions.h"
#include "actor_behavior.h"
#include "path_point_positions.h"
#include "game_loop.h"
#include "actor_behavior_suppressive_fire.h"
#include "x87_round.h"
#include "vocalization_selection.h"
#include "character_tag_accessors.h"
#include "simulation_entity_create.h"
#include "actor_path_movement.h"
#include "actor_unit_management.h"

enum
{
	_sight_blocked_near_target = 3,
	_dialogue_suppressive_fire = 0x20,
	_weapon_blend_easy_or_normal = 0,
	_weapon_blend_heroic = 1,
	_weapon_blend_legendary = 2,
	k_weapon_blend_count = 3
};

#define k_maximum_suppression_start_distance 3.0f
#define k_extra_callout_seconds 2.0f

struct s_suppression_slot
{
	s_slot_header header;
	long start_time;
	s_path_node_position point;
	short callout_ticks;
	short distance_check_delay_ticks;
	byte unknown24[sizeof(s_slot) - 0x24];
};

/* the start of a character's search settings, with times in seconds */
struct s_character_search_settings
{
	byte unknown00[8];
	real maximum_grace_time;
	byte unknown0c[0x14 - 0xc];
	real maximum_target_displacement;
	byte unknown18[4];
	real minimum_suppression_grace_time;
	real maximum_suppression_grace_time;
};

CHECK_SIZE(s_suppression_slot, sizeof(s_slot));
CHECK_OFFSET(s_character_search_settings, maximum_target_displacement, 0x14);
CHECK_OFFSET(s_character_search_settings, maximum_suppression_grace_time, 0x20);

void __stdcall actor_behavior_suppress_covering_fire_aim(long actor_index, s_slot *slot);

// Measures how far the target's known location is from where the actor last saw it.
PRIVATE __forceinline real actor_suppression_target_distance(s_prop_node_view *node, s_prop_view_fields *view)
{
	s_prop_state_view *state = prop_node_state(node);
	return path_point_distance(&state->location, &view->last_seen_position);
}

// Gives priority 1 when line of sight is blocked near the target and its recorded
// location is less than 3 units from where the actor last saw it.
// @retail 0x1b7920
short __stdcall actor_behavior_suppress_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->visibility_rating == _sight_blocked_near_target &&
			actor_suppression_target_distance(node, view) < k_maximum_suppression_start_distance)
		{
			result = k_actor_priority_minimum;
		}
	}
	return result;
}

// Aim at sight height above the last seen position. The callout uses the general search grace
// maximum plus up to two seconds, drawn before the suppression grace period so the random
// sequence stays in order, as in the original.
// @retail 0x1b79d0
bool __stdcall actor_behavior_suppress_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);
	s_prop_node_view *node = prop_node_get(actor_get(actor_index)->prop_ref_index);
	s_prop_state_view *prop_state = prop_node_state(node);
	s_prop_view_fields *view = prop_node_view(node);

	if (view && view->last_seen_time != NONE && character)
	{
		s_suppression_slot *state = (s_suppression_slot *)slot;
		real callout_draw = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
		real callout_seconds = character->maximum_grace_time + callout_draw * k_extra_callout_seconds;
		real upper = character->maximum_suppression_grace_time;
		real lower = character->minimum_suppression_grace_time;
		real grace_draw = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
		real grace_seconds = (real)(lower + (upper - lower) * grace_draw);

		state->point = view->last_seen_position;
		state->point.point.z += prop_state->sight_point_z - prop_state->position.z;
		actor_reset_movement_goal(actor_index);
		state->callout_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * callout_seconds);
		state->start_time = g_game_time_globals->game_time;
		state->distance_check_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * grace_seconds);
		result = true;
	}
	return result;
}

/* Inlining is off here to match the original's code. */
#pragma inline_depth(0)
// Losing the target reference or search settings ends fire immediately. After the grace period,
// require a tracking view and compare the object's actual world position with the last sighting.
// @retail 0x1b7b90
short __stdcall actor_behavior_suppress_evaluate(long actor_index, s_slot *slot, bool active)
{
	// With inlining off, spell out the pool lookups to avoid calls to the accessors.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);
	short result = g_actor_behavior_result_none;

	if (character && actor->prop_ref_index != NONE)
	{
		s_suppression_slot *state = (s_suppression_slot *)slot;

		result = g_actor_behavior_result_continue;
		if (g_game_time_globals->game_time - state->start_time > state->distance_check_delay_ticks)
		{
			s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data + (actor->prop_ref_index & 0xffff) *
				sizeof(s_prop_node_view));
			s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);

			if (view)
			{
				point3f position;

				object_get_world_position(node->object_index, &position);
				if (path_point_world_distance(&view->last_seen_position, &position) > character->maximum_target_displacement)
					result = g_actor_behavior_result_none;
			}
			else
			{
				result = g_actor_behavior_result_none;
			}
		}
	}
	return result;
}
#pragma inline_depth()

// Call out once when the countdown reaches zero.
// @retail 0x1b7c70
void __stdcall actor_behavior_suppress_tick(long actor_index, s_slot *slot)
{
	s_suppression_slot *state = (s_suppression_slot *)slot;

	if (state->callout_ticks > 0 && --state->callout_ticks == 0)
	{
		long unit_index = actor_get(actor_index)->unit_index;

		if (unit_index != NONE)
			vocalization_request(_dialogue_suppressive_fire, unit_index, NONE, NONE, NONE, NULL);
	}
}

long g_actor_behavior_suppress_mask = k_behavior_alert_states;

s_slot_handler_2 g_actor_behavior_suppressive_fire =
{
	{
		_behavior_suppressive_fire, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_suppress_priority, actor_behavior_suppress_evaluate, actor_behavior_suppress_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, actor_behavior_suppress_tick, actor_behavior_suppress_covering_fire_aim
};
static c_slot_mask_initializer actor_suppressive_fire_initialize_mask(g_actor_behavior_suppressive_fire.head.mask,
	g_actor_behavior_suppress_mask);

// Easy and Normal share a blend ramp; Heroic and Legendary each have their own.
// Suppression copies the final blend as a word.
struct s_weapon_difficulty_entry
{
	long unknown00;
	long final_blend;
	long unknown08;
};

struct s_suppression_weapon_settings
{
	byte unknown00[0x98];
	s_weapon_difficulty_entry difficulty[k_weapon_blend_count];
};

CHECK_OFFSET(s_suppression_weapon_settings, difficulty, 0x98);
CHECK_SIZE(s_weapon_difficulty_entry, 0xc);

// Force the conversion inline and keep the stored point if its node has gone away.
PRIVATE __forceinline point3f *actor_suppression_get_world_point(s_path_node_position const *source_point, point3f *world_point)
{
	if (source_point->output_index != NONE)
	{
		if (!path_node_point_to_world(source_point->output_index, &source_point->point, world_point))
			*world_point = source_point->point;
	}
	else
	{
		*world_point = source_point->point;
	}

	return world_point;
}

// Aim, look and fire at the saved point ignoring visibility, using Normal difficulty outside the campaign.
// @retail 0x1b7cc0
void __stdcall actor_behavior_suppress_covering_fire_aim(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	long weapon_index = actor_find_active_weapon(actor_index);
	s_suppression_slot *state = (s_suppression_slot *)slot;
	point3f point;

	actor_suppression_get_world_point(&state->point, &point);
	actor->aiming_mode = _actor_aim_while_moving;
	actor->aiming_direction_type = _actor_direction_point;
	actor->aiming_target.point = point;
	actor->looking_mode = k_behavior_look_requested;
	actor->looking_direction_type = _actor_direction_point;
	actor->looking_target.point = point;
	actor->unknown444 = NONE;
	actor->wants_to_fire = true;
	actor->ignores_visibility = true;
	actor->has_point_target = true;
	// Aim and look in world space, but keep the node-relative point for the firing request.
	actor->requested_target_position = state->point;

	if (weapon_index != NONE)
	{
		s_suppression_weapon_settings *weapon = (s_suppression_weapon_settings *)actor_get_character_weapon_settings(
			actor_index, object_get(weapon_index)->tag_index);

		if (weapon)
		{
			s_weapon_difficulty_entry *entry;
			short difficulty_level = g_current_game->game_type == _game_state_campaign ? g_current_game->difficulty :
				_game_difficulty_normal;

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
