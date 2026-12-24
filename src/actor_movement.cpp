// @flags /O2 /arch:SSE /Gr
/* The movement update of an actor: it picks the direction to move in, runs the steering for the actor's
   unit or the kind of vehicle it drives, notices when the actor stays in one place and decides whether
   it crouches. */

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
void actor_vehicle_steer_by_arc(long actor_index, long vehicle_index, vector3f const *input, vector3f *facing_out,
	short *axis_out, real *throttle_out, bool *is_blocked, bool *has_reached, short pass);
void __stdcall actor_update_forward_flight(long actor_index, long vehicle_index, vector3f *input,
	vector3f *facing_out, short *axis_out, vector3f *movement_out, bool *is_blocked, bool *has_reached, short pass);
void __stdcall actor_update_flight_movement(long actor_index, long object_index, vector3f const *input,
	vector3f *facing_out, short *axis_out, vector3f *movement_out, bool *is_blocked, bool *has_reached, short pass);
void actor_update_strafing_vehicle(long actor_index, long vehicle_index, vector3f const *input, vector3f *facing_out,
	short *axis_out, vector3f *movement_out, bool *is_blocked, bool *has_reached, short pass);
void __stdcall actor_update_vertical_movement(long actor_index, vector3f const *input, vector3f *movement_out,
	short *type_out, vector3f *facing_out, bool *blocked);
void __stdcall actor_update_biped_movement(long actor_index, vector3f const *input, vector3f *facing_out,
	short *type_out, vector3f *movement_out, bool *turning, bool *reached);

// Steers the actor or its vehicle toward the current path point, or along a direct movement if it has one,
// and goes on to the next point as long as the steering reports the current one as reached. pass counts
// these rounds; in round 0 the vehicle and flight steering saves its values of the last tick.
// @retail 0x1f38c0
void actor_update_movement(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short pass = 0;

	actor_update_movement_aim(actor_index);
	actor->reference_facing = actor->forward;
	actor->requires_precise_facing = false;
	actor->can_look_freely = true;

	vector3f normal;
	if (actor->has_movement_override && actor_get_movement_override(actor_index, &normal))
	{
		actor->has_direct_movement = true;
		actor->direct_movement_vector = normal;
	}
	if (actor->has_direct_movement)
	{
		actor->path_direction = actor->direct_movement_vector;
		actor->is_moving = true;
		actor->can_look_freely = false;
	}

	if (actor->movement_pause_ticks > 0)
	{
		actor->movement_pause_ticks--;
		actor->should_stop_moving = true;
	}
	if (actor->should_stop_moving)
	{
		actor->is_moving = false;
	}
	else
	{
		long weapon_index = actor_find_active_weapon(actor_index);
		if (weapon_index != NONE)
		{
			byte const *properties = (byte const *)actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);
			if (properties && (*properties & 1) && *(short *)((byte *)actor + 0x6fe) == 2)
				actor->is_moving = false;
		}
	}

	/* the steering modes are those that actor_refresh_movement_state sets */
	do
	{
		switch (actor->steering_mode)
		{
		case 5:
			actor_vehicle_steer_by_arc(actor_index, actor->vehicle_index, &actor->path_direction, &actor->reference_facing,
				&actor->movement_axis, (real *)&actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			break;
		case 4:
			actor_update_forward_flight(actor_index, actor->vehicle_index, &actor->path_direction, &actor->reference_facing,
				&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			break;
		case 2:
			actor_update_flight_movement(actor_index, actor->vehicle_index, &actor->path_direction, &actor->reference_facing,
				&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			break;
		case 3:
			actor_update_strafing_vehicle(actor_index, actor->vehicle_index, &actor->path_direction, &actor->reference_facing,
				&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			break;
		case 0:
			if (actor->is_flying)
			{
				actor_update_flight_movement(actor_index, actor->unit_index, &actor->path_direction, &actor->reference_facing,
					&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			}
			else
			{
				long unit_index = actor->unit_index;
				byte const *unit = (byte const *)object_get(unit_index);
				if (unit[0xaa] == 0)
				{
					switch (unit[0x3dc])
					{
					case 2:
						actor_update_flight_movement(actor_index, unit_index, &actor->path_direction, &actor->reference_facing,
							&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
						break;
					case 5:
						actor_update_vertical_movement(actor_index, &actor->path_direction, &actor->reference_facing,
							&actor->movement_axis, &actor->movement, &actor->has_reached_waypoint);
						break;
					default:
						actor_update_biped_movement(actor_index, &actor->path_direction, &actor->reference_facing,
							&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint);
						break;
					}
				}
			}
			break;
		default:
			actor->is_moving = false;
			actor->has_reached_waypoint = false;
			actor->movement_axis = 0;
			break;
		}
		pass++;
	} while (!actor->has_direct_movement && actor->has_reached_waypoint && actor_path_advance(actor_index) && actor->is_moving);
	if (actor->has_reached_waypoint)
		actor->is_moving = false;

	/* Counts the ticks in which the actor stays within 0.03 of where it was. After two seconds it counts as
	   stuck, and the path searches get another exclusion mask (0 to 32). */
	if (actor->is_moving)
	{
		vector3f delta;
		delta.i = actor->stuck_reference_position.x - actor->position.x;
		delta.j = actor->stuck_reference_position.y - actor->position.y;
		delta.k = actor->stuck_reference_position.z - actor->position.z;
		if (0.0009f > delta.k * delta.k + delta.j * delta.j + delta.i * delta.i)
		{
			actor->stuck_ticks++;
		}
		else
		{
			actor->stuck_ticks = 0;
			actor->stuck_reference_position = actor->position;
		}
		if (actor->stuck_ticks * g_game_time_globals->rate > 2.0f)
		{
			actor->is_stuck = true;
			if (actor_is_following_path(actor_index))
			{
				if (++actor->path_exclusion_mask > 32)
					actor->path_exclusion_mask = 0;
				actor->stuck_ticks = 0;
			}
		}
	}
	else
	{
		actor->is_stuck = false;
		actor->stuck_reference_position = actor->position;
		actor->stuck_ticks = 0;
	}

	/* after more than five isolated searches, behavior 0x81 (path recovery) is offered for a second */
	if (actor->isolated_search_count > 5)
	{
		actor_behavior_queue_request(actor_index, 0x81, (short)real_to_long((real)g_game_time_globals->ticks_per_second), 3, 1, 0x2f, 3);
		actor->isolated_search_count = 0;
	}
	if (actor->is_moving)
		actor->can_look_freely = false;

	byte const *character = (byte const *)character_movement_settings_get(actor->character_index);
	/* some characters never crouch, nor do passengers */
	bool value = false;
	if ((!character || !(*character & 0x40)) && !actor->is_passenger)
	{
		if (actor_get(actor_index)->has_valid_path && actor->is_moving)
			value = actor->should_crouch_while_moving;
		else
			value = actor->should_crouch_at_rest;
	}
	s_actor_view *current = actor_get(actor_index);
	current->is_crouching = value;
	if (value)
		current->unit_action_requests |= 1;
	else
		current->unit_action_requests &= ~1;

	actor_update_idle_animation(actor_index);
}
