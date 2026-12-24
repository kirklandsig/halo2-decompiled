// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include <math.h>
#include "actor_movement_goals.h"

/* slot handler 0x7c (g_actor_behavior_vehicle_melee) */

struct s_slot_7c
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d[3];
	long unknown10;
	long unknown14;
	bool unknown18;
	byte unknown19[3];
	long prop_index;
	byte unknown20[0x40 - 0x20];
};

/* the collision result this caller reserves: retail's object is 0x5c bytes with
   its flag word at +0x24 (the shared declaration is 0x4c bytes, so the shared
   declaration cannot describe this caller's output) */
struct s_melee_ground_hit
{
	byte unknown00[8];
	point3f point;
	byte unknown14[0x24 - 0x14];
	short unknown24;
	byte unknown26[0x5c - 0x26];
};

/* the prop state's position (actor_props.cpp) */
struct s_prop_state_position
{
	long unknown00;
	point2f position;
	byte unknown0c[0x3c - 0xc];
	long unknown3c;
};

/* the object header (g_object_headers) as these callbacks read it: the object type
   at +3 */
struct s_object_header_type_view
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	byte *object;
};

/* (0, 0, -1), defined in vector_basis_and_quaternion.cpp */
extern vector3f *g_real_math_down3d;

real normalize2d(point2f *v);
void actor_reset_movement_goal(long index);
real ai_probability_per_tick(real fraction);
long object_get_root(long object_index);
point3f *object_get_world_position(long object_index, point3f *result);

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
	return (real)ticks * g_game_time_globals->rate;
}

PRIVATE inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_game_time_globals->field_2_3 * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

// Tells whether the actor's unit has the two markers this attack needs.
// @retail 0x1c0290
bool actor_has_vehicle_melee_markers(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->unknown018 != NONE)
	{
		s_object_marker marker;

		if (object_find_markers(actor->unknown018, 0x11000799, &marker, 1, false))
		{
			long object_index = actor->unknown018;

			if (object_find_markers(object_index, 0x1100079a, &marker, 1, false))
			{
				result = true;
			}
		}
	}
	return result;
}

PRIVATE __forceinline real point2f_distance(point2f const *arg_0, point2f const *arg_1)
{
	real local_0 = arg_0->x - arg_1->x;
	real local_1 = arg_0->y - arg_1->y;
	local_0 *= local_0;
	return (real)sqrt(local_0 + local_1 * local_1);
}

// Returns the priority for striking a target in a vehicle: in range, not too soon, and by chance.
// @retail 0x1c0300
short __stdcall actor_behavior_vehicle_melee_priority(long actor_index)
{
	long result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && actor_has_vehicle_melee_markers(actor_index))
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_state_position *prop = (s_prop_state_position *)prop_node_state(node);
		s_character_melee_settings *entry;

		if ((prop->unknown3c != NONE || object_header_type(node->object_index) == 1) &&
			(entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index)) != NULL &&
			entry->unknown04 >= point2f_distance(&prop->position, (point2f *)&actor->position) &&
			(actor->times[3] == NONE || game_ticks_to_seconds(g_game_time_globals->game_time - actor->times[3]) > entry->unknown18) &&
			ai_probability_per_tick(entry->unknown08) > random_draw_fraction(&g_random_seeds->unknown0))
		{
			result = 3;
		}
	}
	return result;
}

// Ends when the target leaves its vehicle or gets away, or the attack takes too long.
// @retail 0x1c04f0
short __stdcall actor_behavior_vehicle_melee_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_7c *state = (s_slot_7c *)slot;
	short result = g_actor_behavior_result_none;

	if (actor->prop_index == state->prop_index && actor->prop_index != NONE && actor_has_vehicle_melee_markers(actor_index))
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_state_position *prop = (s_prop_state_position *)prop_node_state(node);

		long local_4 = actor->unknown018;
		if (unit_animation_blocks_new_action(local_4))
		{
			result = g_actor_behavior_result_continue;
		}
		else if (prop->unknown3c != NONE || object_header_type(node->object_index) == 1)
		{
			s_character_melee_settings *entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
			bool started = *(volatile bool const *)&state->unknown18;
			real distance = distance2d(&prop->position, (point2f *)&actor->position);

			result = g_actor_behavior_result_continue;
			if (started)
			{
				int local_1 = g_game_time_globals->game_time;
                long local_2 = game_seconds_to_ticks_round(4.0f);
                if (local_1 - state->unknown14 > local_2)
				{
					result = g_actor_behavior_result_none;
				}
			}
			else if (distance > entry->unknown10)
			{
				result = g_actor_behavior_result_none;
			}
			else
			{
				long current_time = g_game_time_globals->game_time;
				if (current_time - state->unknown10 > game_time_seconds_to_ticks(*(real const *)&entry->unknown14))
				{
					result = g_actor_behavior_result_none;
				}
			}
		}
	}
	if (result == g_actor_behavior_result_none)
	{
		g_actor_behavior_handler_table[0x7c]->unknown8 = g_actor_behavior_decision_stamp;
	}
	return result;
}

// Moves the actor to a point above the target's vehicle and strikes when it is just over it.
// @retail 0x1c0670
bool __stdcall actor_behavior_vehicle_melee_move(long actor_index, s_slot *slot)
{
	s_slot_7c *state = (s_slot_7c *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->prop_index);
	s_character_melee_settings *entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
	point3f position;

	object_get_world_position(node->object_index, &position);
	state->unknown0c = false;
	if (2.0f > distance2d((point2f *)&position, (point2f *)&actor->position))
	{
		real height;

		state->unknown0c = true;
		height = actor->position.z - position.z;
		if (height >= 0.0f && entry->unknown0c > height)
		{
			if (!state->unknown18)
			{
				s_game_time_globals *game = g_game_time_globals;
				state->unknown18 = true;
				state->unknown14 = game->game_time;
			}
			long unit_index = actor->unknown018;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				s_unit_request action;

				action.type = 0x1a;
				action.type1a.unknown4 = 0;
				action.type1a.unknown6 = false;
				unit_request_dispatch(actor->unknown018, &action);
			}
		}
	}
	if (actor->unknown040)
	{
		vector3f vector;
		s_melee_ground_hit collision;

		collision.unknown24 = NONE;
		vector.i = g_real_math_down3d->i * 4.0f;
		vector.j = g_real_math_down3d->j * 4.0f;
		vector.k = g_real_math_down3d->k * 4.0f;
		position.x += g_real_math_up3d->i;
		position.y += g_real_math_up3d->j;
		position.z += g_real_math_up3d->k;
		if (collision_trace_line(0x1808c0d, &position, &vector, node->object_index, actor->unknown018,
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

// Notes the target and the time and resets the actor.
// @retail 0x1c0430
bool __stdcall actor_behavior_vehicle_melee_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_7c *state = (s_slot_7c *)slot;

	state->unknown0c = false;
	state->unknown18 = false;
	state->unknown10 = g_game_time_globals->game_time;
	state->unknown14 = g_game_time_globals->game_time;
	state->prop_index = actor->prop_index;
	actor_reset_state(actor_index);
	return true;
}

// Notes the time at which the actor's melee behavior ended, to space out the next one.
// @retail 0x1c04c0
void __stdcall actor_behavior_melee_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->times[3] = g_game_time_globals->game_time;
}

PRIVATE __forceinline bool point2f_normalize_succeeds(point2f *arg_0)
{
	return normalize2d(arg_0) > 0.0f;
}

PRIVATE __forceinline void vector2d_from_points2d_1c0a30(point2f const *a, point2f const *b, point2f *out)
{
	out->x = b->x - a->x;
	out->y = b->y - a->y;
}

// Sets the actor's attack control when over the target, else its rush flag when headed straight for it.
// @retail 0x1c0a30
void __stdcall actor_behavior_vehicle_melee_control(long actor_index, s_slot *slot)
{
	s_slot_7c *state = (s_slot_7c *)slot;

	if (state->unknown0c)
	{
		s_actor_view *local_0 = actor_get(actor_index);
		local_0->flags810 = local_0->flags810 | 0x2000;
	}
	else
	{
		if (actor_get(actor_index)->unknown50c && actor_get(actor_index)->unknown504 == 1)
		{
			s_actor_view *actor = actor_get(actor_index);
			s_prop_state_position *prop = (s_prop_state_position *)prop_node_state(prop_node_get(actor->prop_index));
			point2f direction;
			point2f facing;

			vector2d_from_points2d_1c0a30((point2f const *)&actor->position, &prop->position, &direction);
			if (point2f_normalize_succeeds(&direction))
			{
				facing = *(point2f *)&actor->unknown290;
				if (point2f_normalize_succeeds(&facing) && direction.y * facing.y + direction.x * facing.x > 0.9f)
				{
					actor->unknown482 = true;
				}
			}
		}
	}
}

// Clears the index the behavior keeps when what it refers to goes away.
// @retail 0x1c0b60
void __stdcall actor_behavior_release_reference(long actor_index, s_slot *slot, long index)
{
	s_slot_7c *state = (s_slot_7c *)slot;

	if (state->prop_index == index)
	{
		state->prop_index = NONE;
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
