// @flags /O2 /arch:SSE /Gr
/* The melee attack of a flying actor on a vehicle or on a target that sits in one (0x7c): the actor flies to
   a point above the target and strikes when it is just over it. */

#include "collision_flags.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include <math.h>
#include "actor_movement_goals.h"
#include "actor_behavior_vehicle_melee.h"
#include "view_projection_and_weather.h"
#include "actor_path_movement.h"
#include "ai.h"
#include "object_queries.h"
#include "simulation_entity_create.h"
#include "random_fraction.h"
#include "character_tag_accessors.h"
#include "game_time_conversion.h"
#include "unit_animation_control.h"

/* The state of the behavior. prop_ref_index is the target; the times are game times. */
struct s_slot_7c
{
	s_slot_header header;
	bool is_within_horizontal_range;
	byte unknown0d[3];
	long approach_start_time;
	long attack_start_time;
	bool has_started_attack;
	byte unknown19[3];
	long prop_ref_index;
	byte unknown20[0x40 - 0x20];
};

/* The result of a collision trace (s_collision_test_result), with the two fields used here. */
struct s_melee_ground_hit
{
	byte unknown00[8];
	point3f point;
	byte unknown14[0x24 - 0x14];
	short material_type;
	byte unknown26[0x5c - 0x26];
};

/* The part of a prop's state used here. */
struct s_prop_state_position
{
	long unknown00;
	point2f position;
	byte unknown0c[0x3c - 0xc];
	long vehicle_index;
};

/* An object's header in g_object_headers. Type 1 is a vehicle. */
struct s_object_header_type_view
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	byte *object;
};

/* (0, 0, -1) */
extern vector3f *g_real_math_down3d;

PRIVATE inline byte object_header_type(long object_index)
{
	return ((s_object_header_type_view *)g_object_headers->data)[object_index & 0xffff].type;
}

PRIVATE inline real distance2d(point2f const *a, point2f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;

	return (real)sqrt(dx * dx + dy * dy);
}

PRIVATE inline real game_ticks_to_seconds(long ticks)
{
	return (real)ticks * g_game_time_globals->seconds_per_tick;
}

PRIVATE inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

// Tells whether the model of the actor's unit has the two markers this attack needs.
// @retail 0x1c0290
bool actor_has_vehicle_melee_markers(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->unit_index != NONE)
	{
		s_object_marker marker;

		if (object_find_markers(actor->unit_index, 0x11000799, &marker, 1, false))
		{
			long object_index = actor->unit_index;

			if (object_find_markers(object_index, 0x1100079a, &marker, 1, false))
			{
				result = true;
			}
		}
	}
	return result;
}

PRIVATE __forceinline real point2f_distance(point2f const *a, point2f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	dx *= dx;
	return (real)sqrt(dx + dy * dy);
}

// Priority three requires both attack markers and a vehicle or rider within horizontal initiation range.
// The character's cooldown since the last melee ended (times[3]) must have expired, and a random draw
// must pass the character's per-tick attack probability test.
// @retail 0x1c0300
short __stdcall actor_behavior_vehicle_melee_priority(long actor_index)
{
	long result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE && actor_has_vehicle_melee_markers(actor_index))
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_state_position *prop = (s_prop_state_position *)prop_node_state(node);
		s_character_melee_settings *entry;

		if ((prop->vehicle_index != NONE || object_header_type(node->object_index) == 1) &&
			(entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index)) != NULL &&
			entry->initiation_range >= point2f_distance(&prop->position, (point2f *)&actor->position) &&
			(actor->times[3] == NONE || game_ticks_to_seconds(g_game_time_globals->game_time - actor->times[3]) > entry->cooldown_time) &&
			ai_probability_per_tick(entry->attack_probability) > random_draw_fraction(&g_random_seeds->deterministic_seed))
		{
			result = 3;
		}
	}
	return result;
}

// Requires the same target and both markers. A blocking animation postpones the vehicle and limit checks.
// Pursuit range and approach time apply only before the attack starts. The attack has a four-second limit.
// Ending disables another selection this decision. The volatile read matches the original's code.
// @retail 0x1c04f0
short __stdcall actor_behavior_vehicle_melee_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_7c *state = (s_slot_7c *)slot;
	short result = g_actor_behavior_result_none;

	if (actor->prop_ref_index == state->prop_ref_index && actor->prop_ref_index != NONE && actor_has_vehicle_melee_markers(actor_index))
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_state_position *prop = (s_prop_state_position *)prop_node_state(node);

		long own_unit_index = actor->unit_index;
		if (unit_animation_blocks_new_action(own_unit_index))
		{
			result = g_actor_behavior_result_continue;
		}
		else if (prop->vehicle_index != NONE || object_header_type(node->object_index) == 1)
		{
			s_character_melee_settings *entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
			bool started = *(volatile bool const *)&state->has_started_attack;
			real distance = distance2d(&prop->position, (point2f *)&actor->position);

			result = g_actor_behavior_result_continue;
			if (started)
			{
				int now = g_game_time_globals->game_time;
                long maximum_attack_ticks = game_seconds_to_ticks_round(4.0f);
                if (now - state->attack_start_time > maximum_attack_ticks)
				{
					result = g_actor_behavior_result_none;
				}
			}
			else if (distance > entry->pursuit_range)
			{
				result = g_actor_behavior_result_none;
			}
			else
			{
				long current_time = g_game_time_globals->game_time;
				if (current_time - state->approach_start_time > game_time_seconds_to_ticks(*(real const *)&entry->maximum_approach_time))
				{
					result = g_actor_behavior_result_none;
				}
			}
		}
	}
	if (result == g_actor_behavior_result_none)
	{
		g_actor_behavior_handler_table[0x7c]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
	}
	return result;
}

// A downward trace from one unit above the target sets a goal 2.5 units above the hit, which may be
// on the target's vehicle. The actor can request a strike (0x1a) less than 2 units away horizontally
// if its height above the target is nonnegative and strictly below the strike range.
// @retail 0x1c0670
bool __stdcall actor_behavior_vehicle_melee_move(long actor_index, s_slot *slot)
{
	s_slot_7c *state = (s_slot_7c *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
	s_character_melee_settings *entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
	point3f position;

	object_get_world_position(node->object_index, &position);
	state->is_within_horizontal_range = false;
	if (2.0f > distance2d((point2f *)&position, (point2f *)&actor->position))
	{
		real height;

		state->is_within_horizontal_range = true;
		height = actor->position.z - position.z;
		if (height >= 0.0f && entry->strike_range > height)
		{
			// Entering strike range starts the timer even if the animation blocks the request.
			if (!state->has_started_attack)
			{
				s_game_time_globals *game = g_game_time_globals;
				state->has_started_attack = true;
				state->attack_start_time = game->game_time;
			}
			long unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				s_unit_request action;

				action.type = _unit_request_melee;
				action.melee_animation.animation_variant = 0;
				action.melee_animation.has_melee_facing = false;
				unit_request_dispatch(actor->unit_index, &action);
			}
		}
	}
	if (actor->can_update_path)
	{
		vector3f vector;
		s_melee_ground_hit collision;

		collision.material_type = NONE;
		vector.i = g_real_math_down3d->i * 4.0f;
		vector.j = g_real_math_down3d->j * 4.0f;
		vector.k = g_real_math_down3d->k * 4.0f;
		position.x += g_real_math_up3d->i;
		position.y += g_real_math_up3d->j;
		position.z += g_real_math_up3d->k;
		if (collision_trace_line((k_collision_camera_obstruction_mask | k_collision_leaving_solid_flag), &position, &vector, node->object_index, actor->unit_index,
			(s_collision_test_result *)&collision))
		{
			long object_index = object_get_root(node->object_index);
			s_actor_point_target target;

			point3f point;

			point.x = g_real_math_up3d->i * 2.5f + collision.point.x;
			point.y = g_real_math_up3d->j * 2.5f + collision.point.y;
			point.z = g_real_math_up3d->k * 2.5f + collision.point.z;
			target.point = point;
			target.output_index = NONE;
			return actor_set_point_goal(actor_index, &target, NONE, object_index, true);
		}
		return false;
	}
	return true;
}

// Notes the target and the time, and clears the actor's path and goal.
// @retail 0x1c0430
bool __stdcall actor_behavior_vehicle_melee_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_7c *state = (s_slot_7c *)slot;

	state->is_within_horizontal_range = false;
	state->has_started_attack = false;
	state->approach_start_time = g_game_time_globals->game_time;
	state->attack_start_time = g_game_time_globals->game_time;
	state->prop_ref_index = actor->prop_ref_index;
	actor_reset_state(actor_index);
	return true;
}

// Notes the time at which the melee ended, to space out the next one. The behavior g_actor_behavior_melee
// uses the same function.
// @retail 0x1c04c0
void __stdcall actor_behavior_melee_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->times[3] = g_game_time_globals->game_time;
}

PRIVATE __forceinline bool point2f_normalize_succeeds(point2f *vector)
{
	return normalize2d(vector) > 0.0f;
}

PRIVATE __forceinline void actor_vehicle_melee_offset2d(point2f const *a, point2f const *b, point2f *out)
{
	out->x = b->x - a->x;
	out->y = b->y - a->y;
}

// Sets action flag 0x2000 within horizontal range regardless of height. Farther away, a valid path with
// route_status 1 allows a flight boost if the horizontal facing and target directions have a cosine
// above 0.9.
// @retail 0x1c0a30
void __stdcall actor_behavior_vehicle_melee_control(long actor_index, s_slot *slot)
{
	s_slot_7c *state = (s_slot_7c *)slot;

	if (state->is_within_horizontal_range)
	{
		s_actor_view *striking_actor = actor_get(actor_index);
		striking_actor->unit_action_requests = striking_actor->unit_action_requests | 0x2000;
	}
	else
	{
		if (actor_get(actor_index)->has_valid_path && actor_get(actor_index)->route_status == 1)
		{
			s_actor_view *actor = actor_get(actor_index);
			s_prop_state_position *prop = (s_prop_state_position *)prop_node_state(prop_node_get(actor->prop_ref_index));
			point2f direction;
			point2f facing;

			actor_vehicle_melee_offset2d((point2f const *)&actor->position, &prop->position, &direction);
			if (point2f_normalize_succeeds(&direction))
			{
				facing = *(point2f *)&actor->forward;
				if (point2f_normalize_succeeds(&facing) && direction.y * facing.y + direction.x * facing.x > 0.9f)
				{
					actor->can_flight_boost = true;
				}
			}
		}
	}
}

// Clears the target when that prop is removed. The retreat (0x3a) uses the same function for removed actors.
// @retail 0x1c0b60
void __stdcall actor_behavior_release_reference(long actor_index, s_slot *slot, long index)
{
	s_slot_7c *state = (s_slot_7c *)slot;

	if (state->prop_ref_index == index)
	{
		state->prop_ref_index = NONE;
	}
}

s_slot_handler_2 g_actor_behavior_vehicle_melee =
{
	{
		0x7c, 2, NONE, -2, 0,
		actor_behavior_vehicle_melee_priority, actor_behavior_vehicle_melee_evaluate, actor_behavior_vehicle_melee_start, actor_behavior_melee_stop, NONE, {0},
		0, actor_behavior_release_reference, slot_release_nothing, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_melee_move, 0, actor_behavior_vehicle_melee_control
};
