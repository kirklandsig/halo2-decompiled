// @flags /O2 /Ob1 /arch:SSE /Gr
/* These script commands control what an actor looks at, aims at, follows and fires at. They also control
   movement, waits, formation, animation mode and vehicle speed. The script evaluators in
   hs_game_evaluators.cpp call them to set orders and settings for command_scripts.cpp.
   Start at command_script_start_object_follow for following, command_script_target_player for targeting
   or command_script_move_by_heading for movement. */

#include "string_handles.h"
#include "base_definitions.h"
#include "actor_movement.h"
#include "x87_round.h"
#include "globals.h"
#include "command_scripts.h"
#include "command_script_targeting.h"
#include "unit_facing_axes.h"
#include "squads.h"
#include <math.h>
#include "ai_script_commands.h"
#include "hs_game_evaluators.h"
#include "object_scripted_changes.h"
#include "object_datum.h"
#include "actor_datum.h"
#include "unit_record.h"

#define k_move_heading_forward_limit_degrees 45.0f
#define k_move_heading_right_limit_degrees 135.0f
#define k_vehicle_throttle_speed_threshold 1.5f

enum
{
	k_command_script_animation_mode_count = 7,
	k_command_script_formation_count = 6
};

/* Orders the actor to follow the nearest player within acquisition_radius. The script resumes on finding one.
   The actor drops its path within stop_distance of the player. A new movement goal requires the player to be
   within acquisition_radius of the actor's starting point until the actor first arrives, then within
   follow_radius of that arrival point. */
// @retail 0x276d50
void command_script_start_player_follow(real stop_distance, real acquisition_radius, real follow_radius)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = _script_order_follow;
		script->is_follow_pending = true;
		script->waits_for_arrival = false;
		script->follow_target_index = NONE;
		script->stop_distance_squared = stop_distance * stop_distance;
		script->acquisition_radius_squared = acquisition_radius * acquisition_radius;
		script->follow_radius_squared = follow_radius * follow_radius;
	}
}

// Sets or disables the current script's aim target. Enabling aim cancels the order to lower the weapon.
inline void command_script_set_aim(bool enable, short target_type, long target_index)
{
	long script_index = g_command_script_current_index;
	s_command_script *script = command_script_get(script_index);
	script->has_aim_target = enable;
	if (enable)
	{
		script->aim_target_type = target_type;
		script->aim_target_index = target_index;
		script->lowers_weapon = false;
	}
}

// Sets or disables the current script's look target independently of its aim target.
inline void command_script_set_look(bool enable, short target_type, long target_index)
{
	long script_index = g_command_script_current_index;
	s_command_script *script = command_script_get(script_index);
	script->has_look_target = enable;
	if (enable)
	{
		script->look_target_type = target_type;
		script->look_target_index = target_index;
	}
}

// Orders the actor to follow the object. The script resumes when the object comes within acquisition_radius.
// The three distances work as in command_script_start_player_follow.
// It also makes the object the look and aim target and requests that the actor face it and lower its weapon.
// These settings stay in effect after the script resumes. NONE selects the nearest player in range instead,
// and this call then leaves those settings alone. The volatile writes match the original's code.
// @retail 0x276c00
void command_script_start_object_follow(long object_index, real stop_distance, real acquisition_radius, real follow_radius)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = _script_order_follow;
		script->is_follow_pending = true;
		script->waits_for_arrival = false;
		script->follow_target_index = object_index;
		script->stop_distance_squared = stop_distance * stop_distance;
		script->acquisition_radius_squared = acquisition_radius * acquisition_radius;
		script->follow_radius_squared = follow_radius * follow_radius;
		if (object_index != NONE)
		{
			s_command_script *aim_script = command_script_get(script_index);
			aim_script->has_aim_target = true;
			*(volatile bool *)&aim_script->has_look_target = false;
			*(volatile bool *)&aim_script->lowers_weapon = false;
			aim_script->aim_target_type = _script_target_object;
			aim_script->aim_target_index = object_index;
			s_command_script *look_script = command_script_get(script_index);
			look_script->has_look_target = true;
			look_script->look_target_type = _script_target_object;
			look_script->look_target_index = object_index;
			aim_script->should_face_target = true;
			aim_script->lowers_weapon = true;
		}
	}
}

// Enables or disables both looking and aiming at the specified script point.
// @retail 0x276f80
void command_script_target_point(bool enable, long point_index)
{
	if (g_command_script_current_index != NONE)
	{
		command_script_set_aim(enable, _script_target_point, point_index);
		command_script_set_look(enable, _script_target_point, point_index);
	}
}

// Sets or clears the aim override. A new object target also cancels a separate look target.
inline void command_script_set_aim_at_object(bool enable, long object_index)
{
	long script_index = g_command_script_current_index;
	s_command_script *script = command_script_get(script_index);
	script->has_aim_target = enable;
	if (enable)
	{
		script->has_look_target = false;
		script->aim_target_type = _script_target_object;
		script->aim_target_index = object_index;
		script->lowers_weapon = false;
	}
}

/* Returns the script at the slot given by the low 16 bits of index.
   This version of command_script_get uses the pool pointer the caller read once
   to match the original's code. */
inline s_command_script *command_script_pool_get(s_record_pool *scripts, long index)
{
	return &((s_command_script *)scripts->data)[index & k_command_script_index_mask];
}

/* Look and aim at the nearest player the actor has noticed, falling back to the nearest by head
   position. Disabling the command or finding no player clears both targets. */
// @retail 0x276fd0
void command_script_target_player(bool enable)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE && g_command_script_current_actor_index != NONE)
	{
		s_record_pool *scripts = g_command_scripts;
		s_command_script *script = command_script_pool_get(scripts, script_index);
		/* Kept in a local to match the original's code. */
		bool off = false;
		if (enable)
		{
			long object_index = actor_find_player_to_watch(g_command_script_current_actor_index);
			if (object_index != NONE)
			{
				script->has_aim_target = true;
				script->aim_target_type = _script_target_object;
				script->aim_target_index = object_index;
				s_command_script *look_script = command_script_pool_get(scripts, script_index);
				look_script->has_look_target = true;
				look_script->look_target_type = _script_target_object;
				look_script->look_target_index = object_index;
				script->lowers_weapon = off;
			}
			else
			{
				script->has_aim_target = off;
				command_script_pool_get(scripts, script_index)->has_look_target = off;
			}
		}
		else
		{
			script->has_aim_target = off;
			command_script_pool_get(scripts, script_index)->has_look_target = off;
		}
	}
}

/* Makes the actor look at the nearest player it has noticed or remembers. If it knows
   none, it chooses the nearest by distance between heads. Disabling the command or
   finding no player clears the look target. The aim target stays unchanged.
   Without a current actor nothing changes. */
// @retail 0x2770c0
void command_script_look_at_player(bool enable)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE && g_command_script_current_actor_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		if (enable)
		{
			long object_index = actor_find_player_to_watch(g_command_script_current_actor_index);
			if (object_index != NONE)
			{
				script->has_look_target = true;
				script->look_target_type = _script_target_object;
				script->look_target_index = object_index;
				return;
			}
		}
		script->has_look_target = false;
	}
}

// Enables or disables both looking and aiming at the specified object.
// @retail 0x277060
void command_script_target_object(bool enable, long object_index)
{
	if (g_command_script_current_index != NONE)
	{
		command_script_set_aim_at_object(enable, object_index);
		command_script_set_look(enable, _script_target_object, object_index);
	}
}

// Orders the actor to move the given distance along the heading. The facing angle is relative to that heading.
// A biped faces forward within 45 degrees and right from 135 degrees on either side.
// Between those limits positive angles face backward and negative angles face left.
// The mapping looks wrong but is what the code does: 180 degrees faces right, not backward.
// @retail 0x277120
void command_script_move_by_heading(real heading_degrees, real distance, real facing_degrees)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->primary_argument = distance;
		script->type = _script_order_move_by_heading;
		script->reference = NONE;
		script->secondary_argument = heading_degrees;
		if (fabs(facing_degrees) <= k_move_heading_forward_limit_degrees)
			script->selector = _facing_axis_forward;
		else if (facing_degrees > 0.0f && facing_degrees < k_move_heading_right_limit_degrees)
			script->selector = _facing_axis_backward;
		else if (facing_degrees < 0.0f && facing_degrees > -k_move_heading_right_limit_degrees)
			script->selector = _facing_axis_left;
		else if (fabs(facing_degrees) >= k_move_heading_right_limit_degrees)
			script->selector = _facing_axis_right;
	}
}

// Enables or disables firing. Enabling fire with an object sets it as the script's aim target
// and clears the look target. Disabling fire or passing NONE leaves both targets unchanged.
// @retail 0x2771d0
void command_script_fire_at_object(bool enable, long object_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->is_firing = enable;
		if (enable && object_index != NONE)
		{
			script->has_aim_target = true;
			script->aim_target_type = _script_target_object;
			script->aim_target_index = object_index;
			script->has_look_target = false;
		}
	}
}

/* Makes the script wait. The order counts in ticks. A negative tick count never expires. */
// @retail 0x277250
void command_script_wait_seconds(real seconds)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = _script_order_wait;
		script->primary_argument = (real)real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
	}
}

// Enables or disables firing. Enabling fire with a point sets it as the script's aim target
// and clears the look target. Disabling fire or passing NONE leaves both targets unchanged.
// @retail 0x277210
void command_script_fire_at_point(bool enable, long point_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->is_firing = enable;
		if (enable && point_index != NONE)
		{
			script->has_aim_target = true;
			script->aim_target_type = _script_target_point;
			script->aim_target_index = point_index;
			script->has_look_target = false;
		}
	}
}

/* These string handles name the animation modes offered by command_script_set_animation_mode. */
long g_command_script_animation_mode_table[k_command_script_animation_mode_count] =
{
	_animation_mode_after_script,
	_unit_mode_ignores_facing,
	_animation_mode_default,
	_animation_mode_retreat,
	_unit_mode_skip_idle_turn,
	_animation_mode_impulse_reaction,
	_animation_flinch
};

// Selects one of seven animation modes by index or clears the override for an invalid index.
// @retail 0x2775d0
void command_script_set_animation_mode(short mode_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		if (mode_index >= 0 && mode_index < k_command_script_animation_mode_count)
			script->animation_mode_name = g_command_script_animation_mode_table[mode_index];
		else
			script->animation_mode_name = NONE;
	}
}

// Orders the actor to crouch and hold the selected formation. The script points set its heading and destination.
// The actor invites others of its behavior class from ai_index or, for NONE, its squad.
// The order stores ai_index in the bits of primary_argument.
// @retail 0x277620
void command_script_set_formation(short formation_mode, long ai_index, long start_point_index, long end_point_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE && formation_mode >= 0 && formation_mode < k_command_script_formation_count)
	{
		s_command_script *script = command_script_get(script_index);
		script->selector = formation_mode;
		*(long *)&script->primary_argument = ai_index;
		script->type = _script_order_formation;
		script->reference = start_point_index;
		script->second_reference = end_point_index;
		script->should_crouch = true;
	}
}

/* Sets the vehicle's velocity along its forward axis and saves the signed speed as the script override.
   Only the driver can set the speed. Path steering treats zero as the default speed scale.
   For strafing and arc-steering vehicles, also sets the previous throttle, from which steering limits its
   next increase. It becomes full forward or reverse, or zero for a speed below 1.5 in either direction.
   The first steering pass of a tick saves the current throttle in the same field. */
// @retail 0x277680
void __stdcall command_script_set_vehicle_speed(real forward_speed)
{
	if (g_command_script_current_actor_index != NONE && g_command_script_current_index != NONE)
	{
		// The squad lookup and the steering code use different views of the same actor.
		s_actor_view *actor = (s_actor_view *)actor_datum_get(g_command_script_current_actor_index);
		s_command_script *script = command_script_get(g_command_script_current_index);
		if (actor->is_driver)
		{
			long object_index = actor->vehicle_index;
			// The vehicle extends the common object record with its driving controls.
			s_vehicle_record *vehicle = (s_vehicle_record *)OBJECT_DATUM_AT(object_index);
			object_set_velocity_along_axes(object_index, forward_speed, 0.0f, 0.0f);
			vehicle->speed = forward_speed;
			script->has_speed_override = true;
			script->speed_override = forward_speed;
			real throttle_for_requested_speed;
			if (fabs(forward_speed) < k_vehicle_throttle_speed_threshold)
				throttle_for_requested_speed = 0.0f;
			else
				throttle_for_requested_speed = forward_speed > 0.0f ? 1.0 : -1.0;
			switch (actor->steering_mode)
			{
			case _actor_steer_strafing_vehicle:
				actor->previous_forward_throttle = throttle_for_requested_speed;
				break;
			case _actor_steer_by_arc:
				actor->previous_arc_throttle = throttle_for_requested_speed;
				break;
			}
		}
	}
}
