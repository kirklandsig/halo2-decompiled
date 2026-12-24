// @flags /O2 /arch:SSE /Gr
/* ACTOR_MOVEMENT.CPP: an actor's movement update: it picks the path point or
   the plane it moves toward, runs the mover for the kind of thing it drives,
   notices when it stays in one place and chooses its movement speed */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_path_movement.h"
#include "slot_handler.h"

void actor_update_movement_aim(long actor_index);
long actor_find_active_weapon(long actor_index);
void *actor_get_character_weapon_settings(long actor_index, long key);
long character_movement_settings_get(long character_index);
bool actor_behavior_queue_request(long index, short a, short b, long unknown, short c, short d, short e);
void actor_update_idle_animation(long actor_index);
void actor_vehicle_steer_by_arc(long arg_0, long arg_1, vector3f const *arg_2, vector3f *arg_3,
	short *arg_4, real *arg_5, bool *arg_6, bool *arg_7, short arg_8);
void __stdcall actor_update_forward_flight(long arg_0, long arg_1, vector3f *arg_2,
	vector3f *arg_3, short *arg_4, vector3f *arg_5, bool *arg_6, bool *arg_7, short arg_8);
void __stdcall actor_update_flight_movement(long arg_0, long arg_1, vector3f const *arg_2,
	vector3f *arg_3, short *arg_4, vector3f *arg_5, bool *arg_6, bool *arg_7, short arg_8);
void actor_update_strafing_vehicle(long arg_0, long arg_1, vector3f const *arg_2, vector3f *arg_3,
	short *arg_4, vector3f *arg_5, bool *arg_6, bool *arg_7, short arg_8);
void __stdcall actor_update_vertical_movement(long actor_index, vector3f const *input, vector3f *movement_out,
	short *type_out, vector3f *facing_out, bool *blocked);
void __stdcall actor_update_biped_movement(long actor_index, vector3f const *input, vector3f *facing_out,
	short *type_out, vector3f *movement_out, bool *turning, bool *reached);

// Steers the actor or its vehicle toward the next path point and checks for a lack of progress.
// @retail 0x1f38c0
void actor_update_movement(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short pass = 0;

	actor_update_movement_aim(actor_index);
	actor->unknown6d4 = actor->unknown290;
	actor->unknown6d2 = false;
	actor->unknown6d1 = true;

	vector3f normal;
	if (actor->unknown605 && actor_get_movement_override(actor_index, &normal))
	{
		actor->unknown456 = true;
		actor->unknown458 = normal;
	}
	if (actor->unknown456)
	{
		actor->unknown5ec = actor->unknown458;
		actor->unknown5d0 = true;
		actor->unknown6d1 = false;
	}

	if (actor->unknown61e > 0)
	{
		actor->unknown61e--;
		actor->unknown480 = true;
	}
	if (actor->unknown480)
	{
		actor->unknown5d0 = false;
	}
	else
	{
		long weapon_index = actor_find_active_weapon(actor_index);
		if (weapon_index != NONE)
		{
			byte const *properties = (byte const *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);
			if (properties && (*properties & 1) && *(short *)((byte *)actor + 0x6fe) == 2)
				actor->unknown5d0 = false;
		}
	}

	do
	{
		switch (actor->unknown270)
		{
		case 5:
			actor_vehicle_steer_by_arc(actor_index, actor->unknown26c, &actor->unknown5ec, &actor->unknown6d4,
				&actor->unknown5d6, (real *)&actor->unknown814, &actor->unknown5d3, &actor->unknown5d2, pass);
			break;
		case 4:
			actor_update_forward_flight(actor_index, actor->unknown26c, &actor->unknown5ec, &actor->unknown6d4,
				&actor->unknown5d6, &actor->unknown814, &actor->unknown5d3, &actor->unknown5d2, pass);
			break;
		case 2:
			actor_update_flight_movement(actor_index, actor->unknown26c, &actor->unknown5ec, &actor->unknown6d4,
				&actor->unknown5d6, &actor->unknown814, &actor->unknown5d3, &actor->unknown5d2, pass);
			break;
		case 3:
			actor_update_strafing_vehicle(actor_index, actor->unknown26c, &actor->unknown5ec, &actor->unknown6d4,
				&actor->unknown5d6, &actor->unknown814, &actor->unknown5d3, &actor->unknown5d2, pass);
			break;
		case 0:
			if (actor->unknown229)
			{
				actor_update_flight_movement(actor_index, actor->unknown018, &actor->unknown5ec, &actor->unknown6d4,
					&actor->unknown5d6, &actor->unknown814, &actor->unknown5d3, &actor->unknown5d2, pass);
			}
			else
			{
				long unit_index = actor->unknown018;
				byte const *unit = (byte const *)object_get(unit_index);
				if (unit[0xaa] == 0)
				{
					switch (unit[0x3dc])
					{
					case 2:
						actor_update_flight_movement(actor_index, unit_index, &actor->unknown5ec, &actor->unknown6d4,
							&actor->unknown5d6, &actor->unknown814, &actor->unknown5d3, &actor->unknown5d2, pass);
						break;
					case 5:
						actor_update_vertical_movement(actor_index, &actor->unknown5ec, &actor->unknown6d4,
							&actor->unknown5d6, &actor->unknown814, &actor->unknown5d2);
						break;
					default:
						actor_update_biped_movement(actor_index, &actor->unknown5ec, &actor->unknown6d4,
							&actor->unknown5d6, &actor->unknown814, &actor->unknown5d3, &actor->unknown5d2);
						break;
					}
				}
			}
			break;
		default:
			actor->unknown5d0 = false;
			actor->unknown5d2 = false;
			actor->unknown5d6 = 0;
			break;
		}
		pass++;
	} while (!actor->unknown456 && actor->unknown5d2 && actor_path_advance(actor_index) && actor->unknown5d0);
	if (actor->unknown5d2)
		actor->unknown5d0 = false;

	/* counts the ticks the actor stays within 0.03 of where it was */
	if (actor->unknown5d0)
	{
		vector3f delta;
		delta.i = actor->unknown5dc.x - actor->position.x;
		delta.j = actor->unknown5dc.y - actor->position.y;
		delta.k = actor->unknown5dc.z - actor->position.z;
		if (0.0009f > delta.k * delta.k + delta.j * delta.j + delta.i * delta.i)
		{
			actor->unknown5da++;
		}
		else
		{
			actor->unknown5da = 0;
			actor->unknown5dc = actor->position;
		}
		if (actor->unknown5da * g_game_time_globals->rate > 2.0f)
		{
			actor->unknown5d8 = true;
			if (actor_is_following_path(actor_index))
			{
				if (++actor->unknown5b4 > 32)
					actor->unknown5b4 = 0;
				actor->unknown5da = 0;
			}
		}
	}
	else
	{
		actor->unknown5d8 = false;
		actor->unknown5dc = actor->position;
		actor->unknown5da = 0;
	}

	if (actor->unknown5e8 > 5)
	{
		actor_behavior_queue_request(actor_index, 0x81, (short)real_to_long((real)g_game_time_globals->field_2_3), 3, 1, 0x2f, 3);
		actor->unknown5e8 = 0;
	}
	if (actor->unknown5d0)
		actor->unknown6d1 = false;

	byte const *character = (byte const *)character_movement_settings_get(actor->unknown054);
	bool value = false;
	if ((!character || !(*character & 0x40)) && !actor->unknown267)
	{
		if (actor_get(actor_index)->unknown50c && actor->unknown5d0)
			value = actor->unknown44a;
		else
			value = actor->unknown449;
	}
	s_actor_view *current = actor_get(actor_index);
	current->unknown5d4 = value;
	if (value)
		current->flags810 |= 1;
	else
		current->flags810 &= ~1;

	actor_update_idle_animation(actor_index);
}
