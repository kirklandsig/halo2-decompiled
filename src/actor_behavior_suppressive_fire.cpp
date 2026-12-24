// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "path_point_positions.h"
#include "unit_weapon_views.h"

static __forceinline long real_to_long(real value);

/* slot type 0x1e: the actor goes to its prop's point */

struct s_slot_1e
{
	s_slot_header header;
	long start_time;
	s_path_node_position point;
	short ticks;
	short delay;
	byte unknown24[0x40 - 0x24];
};

/* the block of the actor's character tag actor_get_character_search_settings returns */
struct s_character_search_settings
{
	byte unknown00[8];
	real maximum_grace_time;
	byte unknown0c[0x14 - 0xc];
	real distance;
	byte unknown18[4];
	real minimum_suppression_grace_time;
	real maximum_suppression_grace_time;
};

void *actor_get_character_search_settings(long actor_index);
point3f *object_get_world_position(long object_index, point3f *result);
void actor_reset_movement_goal(long index);

short __stdcall actor_behavior_suppress_priority(long actor_index);
short __stdcall actor_behavior_suppress_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_suppress_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_suppress_tick(long actor_index, s_slot *slot);
void __stdcall actor_behavior_suppress_covering_fire_aim(long actor_index, s_slot *slot);

/* whether the actor's prop is in state 3 within 3 of where it should be */
PRIVATE __forceinline real actor_suppression_target_distance(s_prop_node_view *arg_0, s_prop_view_fields *arg_1)
{
    s_prop_state_view *local_0 = prop_node_state(arg_0);
    return path_point_distance(&local_0->location, &arg_1->last_seen_position);
}

// Returns priority one when the hidden target is within three units of the remembered firing point.
// @retail 0x1b7920
short __stdcall actor_behavior_suppress_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && view->visibility_rating == 3 &&
			actor_suppression_target_distance(node, view) < 3.0f)
		{
			result = 1;
		}
	}
	return result;
}

/* the delay is random_real_between's interval (bounds upper first, then the
   draw, rounded by its (real) cast), kept on the x87 stack as retail does;
   a call to random_real_between itself is computed in SSE after the call to
   actor_reset_movement_goal here (74 differences) */
// @retail 0x1b79d0
bool __stdcall actor_behavior_suppress_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);
	s_prop_node_view *node = prop_node_get(actor_get(actor_index)->prop_index);
	s_prop_state_view *s_actor_object_observation = prop_node_state(node);
	s_prop_view_fields *view = prop_node_view(node);

	if (view && view->last_seen_time != NONE && character)
	{
		s_slot_1e *state = (s_slot_1e *)slot;
		real sample = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
		real ticks = character->maximum_grace_time + sample * 2.0f;
		real upper = character->maximum_suppression_grace_time;
		real lower = character->minimum_suppression_grace_time;
		real sample2 = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
		real delay = (real)(lower + (upper - lower) * sample2);

		state->point = view->last_seen_position;
		state->point.point.z += s_actor_object_observation->sight_point_z - s_actor_object_observation->position.z;
		actor_reset_movement_goal(actor_index);
		state->ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * ticks);
		state->start_time = g_game_time_globals->game_time;
		state->delay = (short)real_to_long(g_game_time_globals->ticks_per_second * delay);
		result = true;
	}
	return result;
}

#pragma inline_depth(0)
/* the slot's status: continue (g_actor_behavior_result_continue) while the delay runs, or once it is
   over while the prop's point is within the character's distance of the
   prop's object; finished (g_actor_behavior_result_none) otherwise. Retail calls prop_view_get_from_node out of line here, so
   inlining is off for this function and the actor and prop node lookups are
   written out; the result is one local, as retail reloads g_actor_behavior_result_continue for it
   after the calls. */
// @retail 0x1b7b90
short __stdcall actor_behavior_suppress_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);
	short result = g_actor_behavior_result_none;

	if (character && actor->prop_index != NONE)
	{
		s_slot_1e *state = (s_slot_1e *)slot;

		result = g_actor_behavior_result_continue;
		if (g_game_time_globals->game_time - state->start_time > state->delay)
		{
			s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data + (actor->prop_index & 0xffff) * sizeof(s_prop_node_view));
			s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);

			if (view)
			{
				point3f position;

				object_get_world_position(node->object_index, &position);
				if (path_point_world_distance(&view->last_seen_position, &position) > character->distance)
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

// Counts down the speech timer and requests a vocalization when it expires.
// @retail 0x1b7c70
void __stdcall actor_behavior_suppress_tick(long actor_index, s_slot *slot)
{
	s_slot_1e *state = (s_slot_1e *)slot;

	if (state->ticks > 0 && --state->ticks == 0)
	{
		long unit_index = actor_get(actor_index)->unit_index;

		if (unit_index != NONE)
			vocalization_request(0x20, unit_index, NONE, NONE, NONE, NULL);
	}
}

long g_actor_behavior_suppress_mask = 0x1ff8;

// retail sets mask at start-up from the constant at g_actor_behavior_suppress_mask
s_slot_handler_2 g_actor_behavior_suppressive_fire =
{
	{
		0x1e, 2, 0, -2, 0,
		actor_behavior_suppress_priority, actor_behavior_suppress_evaluate, actor_behavior_suppress_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, actor_behavior_suppress_tick, actor_behavior_suppress_covering_fire_aim
};
static c_slot_mask_initializer actor_suppressive_fire_initialize_mask(g_actor_behavior_suppressive_fire.head.mask, g_actor_behavior_suppress_mask);

/* how the actor's character uses its weapon, by difficulty */
struct s_weapon_difficulty_entry
{
	long unknown0;
	long final_blend;
	long unknown8;
};

struct s_character_weapon_1e
{
	byte unknown00[0x98];
	s_weapon_difficulty_entry difficulty[3];
};

PRIVATE __forceinline point3f *actor_suppression_get_world_point(s_path_node_position const *arg_0, point3f *arg_1)
{
	if (arg_0->output_index != NONE)
	{
		if (!path_node_point_to_world(arg_0->output_index, &arg_0->point, arg_1))
			*arg_1 = arg_0->point;
	}
	else
	{
		*arg_1 = arg_0->point;
	}

	return arg_1;
}

// Aims and fires at the saved point with the final weapon blend value for this difficulty.
// @retail 0x1b7cc0
void __stdcall actor_behavior_suppress_covering_fire_aim(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	long weapon_index = actor_find_active_weapon(actor_index);
	s_slot_1e *state = (s_slot_1e *)slot;
	point3f point;

	actor_suppression_get_world_point(&state->point, &point);
	actor->aiming_mode = 3;
	actor->aiming_direction_type = 3;
	actor->aiming_target.point = point;
	actor->looking_mode = 2;
	actor->looking_direction_type = 3;
	actor->looking_target.point = point;
	actor->unknown444 = NONE;
	actor->wants_to_fire = true;
	actor->ignores_visibility = true;
	actor->has_point_target = true;
	actor->unknown490_point = state->point;
	if (weapon_index != NONE)
	{
		s_character_weapon_1e *weapon = (s_character_weapon_1e *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);

		if (weapon)
		{
			s_weapon_difficulty_entry *entry;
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