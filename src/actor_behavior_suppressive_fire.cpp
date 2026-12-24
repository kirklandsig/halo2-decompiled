// @flags /O2 /arch:SSE /Gr
/* The suppressive fire behavior (type 0x1e): the actor fires at the place where it last saw a target that is
   now behind cover. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "path_point_positions.h"
#include "unit_weapon_views.h"

static __forceinline long real_to_long(real value);

/* What the behavior keeps in its slot: the point to fire at, the ticks left until the unit calls out, and the
   delay in ticks before the target's position matters. */
struct s_slot_1e
{
	s_slot_header header;
	long start_time;
	s_path_node_position point;
	short ticks;
	short delay;
	byte unknown24[0x40 - 0x24];
};

/* the start of a character's search settings, with times in seconds */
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

// Measures how far the target's known location is from where the actor last saw it.
PRIVATE __forceinline real actor_suppression_target_distance(s_prop_node_view *node, s_prop_view_fields *view)
{
    s_prop_state_view *state = prop_node_state(node);
    return path_point_distance(&state->location, &view->last_seen_position);
}

// Gives priority 1 when the line of sight is blocked near the target (rating 3) and its recorded
// location is less than 3 units from where the actor last saw it.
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

// Clears the movement goal and saves the last seen position plus the target's sight point offset.
// The callout timer uses the maximum search grace time plus up to two seconds. The separate suppression
// delay controls the distance check. The order of the draws matches the original's code.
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

/* Inlining is off here to match the original's code. */
#pragma inline_depth(0)
// Requires a target and search settings throughout. After the suppression delay, stops if the tracking
// view is missing or the target's world position is too far from where it was last seen.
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

// Has the unit call out (0x20) once, when the ticks run out.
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

/* The actor states in which the behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for
   an actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_suppress_mask = 0x1ff8;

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

/* How the actor's character uses its weapon: the first entry is for difficulty 0 and 1, the others for 2 and
   3. */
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

// Converts a path point to world coordinates.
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

// Aims, looks and fires at the saved point, whether or not the target is seen, with a firing pattern set by
// the difficulty. Outside the campaign the difficulty counts as 1.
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
	actor->requested_target_position = state->point;
	if (weapon_index != NONE)
	{
		s_character_weapon_1e *weapon = (s_character_weapon_1e *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);

		if (weapon)
		{
			s_weapon_difficulty_entry *entry;
			short difficulty_level = g_current_game_options->state == 1 ? g_current_game_options->difficulty : 1;

			switch (difficulty_level)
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