// @flags /O2 /Ob1 /arch:SSE /Gr
/* The script commands that change the command script being run: what its actor looks and aims at, follows
   and fires at, how it moves, waits and stands in formation, and the speed of its vehicle. Each writes the
   order or a setting into the script's record; command_scripts.cpp carries it out. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "command_scripts.h"
#include "command_script_targeting.h"
#include "squads.h"
#include <math.h>

/* Makes the actor follow the nearest player within b, while the script goes on as soon as there is one. a, b
   and c are the distances that command_script_approach_object describes. */
// @retail 0x276d50
void command_script_start_player_follow(real a, real b, real c)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = 0x14;
		script->is_follow_pending = true;
		script->waits_for_arrival = false;
		script->follow_target_index = NONE;
		script->stop_distance_squared = a * a;
		script->acquisition_radius_squared = b * b;
		script->follow_radius_squared = c * c;
	}
}

inline void command_script_set_look(bool enable, short type, long index)
{
	long script_index = g_command_script_current_index;
	s_command_script *script = command_script_get(script_index);
	script->has_look_target = enable;
	if (enable)
	{
		script->look_target_type = type;
		script->look_target_index = index;
		script->lowers_weapon = false;
	}
}

inline void command_script_set_aim(bool enable, short type, long index)
{
	long script_index = g_command_script_current_index;
	s_command_script *script = command_script_get(script_index);
	script->has_aim_target = enable;
	if (enable)
	{
		script->aim_target_type = type;
		script->aim_target_index = index;
	}
}

// Looks and aims at the object and resumes the script once the object is closer than b. NONE selects
// the nearest player. The distances match command_script_approach_object. The volatile writes match
// the original's code.
// @retail 0x276c00
void command_script_start_object_follow(long object_index, real a, real b, real c)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = 0x14;
		script->is_follow_pending = true;
		script->waits_for_arrival = false;
		script->follow_target_index = object_index;
		script->stop_distance_squared = a * a;
		script->acquisition_radius_squared = b * b;
		script->follow_radius_squared = c * c;
		if (object_index != NONE)
		{
			s_command_script *look_script = command_script_get(script_index);
			look_script->has_look_target = true;
			*(volatile bool *)&look_script->has_aim_target = false;
			*(volatile bool *)&look_script->lowers_weapon = false;
			look_script->look_target_type = 1;
			look_script->look_target_index = object_index;
			s_command_script *aim_script = command_script_get(script_index);
			aim_script->has_aim_target = true;
			aim_script->aim_target_type = 1;
			aim_script->aim_target_index = object_index;
			look_script->should_face_target = true;
			look_script->lowers_weapon = true;
		}
	}
}

// Enables or disables both looking and aiming at the specified script point.
// @retail 0x276f80
void command_script_target_point(bool enable, long point_index)
{
	if (g_command_script_current_index != NONE)
	{
		command_script_set_look(enable, 2, point_index);
		command_script_set_aim(enable, 2, point_index);
	}
}

inline void command_script_set_look_at_object(bool enable, long object_index)
{
	long script_index = g_command_script_current_index;
	s_command_script *script = command_script_get(script_index);
	script->has_look_target = enable;
	if (enable)
	{
		script->has_aim_target = false;
		script->look_target_type = 1;
		script->look_target_index = object_index;
		script->lowers_weapon = false;
	}
}

long actor_find_player_to_watch(long actor_index);
extern long g_command_script_current_actor_index;

/* As command_script_get, on a pool that the caller has read once. Written this way to match the original's
   code. */
inline s_command_script *command_script_pool_get(s_record_pool *scripts, long index)
{
	return &((s_command_script *)scripts->data)[index & 0xffff];
}

/* Makes the actor look and aim at the player that actor_find_player_to_watch gives, and stop both when there
   is none or when disabled. */
// @retail 0x276fd0
void command_script_target_player(bool enable)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE && g_command_script_current_actor_index != NONE)
	{
		s_record_pool *scripts = g_command_scripts;
		s_command_script *script = command_script_pool_get(scripts, script_index);
		bool looking = false;
		if (enable)
		{
			long object_index = actor_find_player_to_watch(g_command_script_current_actor_index);
			if (object_index != NONE)
			{
				script->has_look_target = true;
				script->look_target_type = 1;
				script->look_target_index = object_index;
				s_command_script *aim_script = command_script_pool_get(scripts, script_index);
				aim_script->has_aim_target = true;
				aim_script->aim_target_type = 1;
				aim_script->aim_target_index = object_index;
				script->lowers_weapon = looking;
			}
			else
			{
				script->has_look_target = looking;
				command_script_pool_get(scripts, script_index)->has_aim_target = looking;
			}
		}
		else
		{
			script->has_look_target = looking;
			command_script_pool_get(scripts, script_index)->has_aim_target = looking;
		}
	}
}

/* Sets only the script's aim target, which controls where the actor looks. Disabling the command or
   finding no player clears that target. */
// @retail 0x2770c0
void command_script_aim_at_player(bool enable)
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
				script->has_aim_target = true;
				script->aim_target_type = 1;
				script->aim_target_index = object_index;
				return;
			}
		}
		script->has_aim_target = false;
	}
}

// Enables or disables both looking and aiming at the specified object.
// @retail 0x277060
void command_script_target_object(bool enable, long object_index)
{
	if (g_command_script_current_index != NONE)
	{
		command_script_set_look_at_object(enable, object_index);
		command_script_set_aim(enable, 1, object_index);
	}
}

// Moves distance b along heading a. Both a and c are in degrees. For bipeds, |c| up to 45 faces forward
// (0) and |c| of 135 or more faces right (3). Between those limits, positive c faces backward (1) and
// negative c faces left (2).
// @retail 0x277120
void command_script_move_by_heading(real a, real b, real c)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->primary_argument = b;
		script->type = 4;
		script->reference = NONE;
		script->secondary_argument = a;
		if (fabs(c) <= 45.0f)
			script->value_short = 0;
		else if (c > 0.0f && c < 135.0f)
			script->value_short = 1;
		else if (c < 0.0f && c > -135.0f)
			script->value_short = 2;
		else if (fabs(c) >= 135.0f)
			script->value_short = 3;
	}
}

// Enabling fire with an object sets it as the script's look target for firing and clears the aim target.
// Disabling fire or passing NONE leaves both targets unchanged.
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
			script->has_look_target = true;
			script->look_target_type = 1;
			script->look_target_index = object_index;
			script->has_aim_target = false;
		}
	}
}

/* Makes the script wait. The order counts in ticks. */
// @retail 0x277250
void command_script_wait_seconds(real seconds)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = 0;
		script->primary_argument = (real)real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
	}
}

// Enabling fire with a point sets it as the script's look target for firing and clears the aim target.
// Disabling fire or passing NONE leaves both targets unchanged.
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
			script->has_look_target = true;
			script->look_target_type = 2;
			script->look_target_index = point_index;
			script->has_aim_target = false;
		}
	}
}

/* These string handles name the animation modes offered by command_script_set_animation_mode. */
long g_command_script_animation_mode_table[7] = { 0x06000085, 0x06000084, 0x06000086, 0x04000089, 0x07000039, 0x070000c9, 0x0700002c };

// Selects one of seven animation modes by index or clears the override for an invalid index.
// @retail 0x2775d0
void command_script_set_animation_mode(short index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		if (index >= 0 && index < 7)
			script->animation_mode_name = g_command_script_animation_mode_table[index];
		else
			script->animation_mode_name = NONE;
	}
}

// Selects one of six formations for the group index_a and sets the script's crouch flag.
// The formation runs from script point index_b to script point index_c.
// @retail 0x277620
void command_script_set_formation(short value, long index_a, long index_b, long index_c)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE && value >= 0 && value < 6)
	{
		s_command_script *script = command_script_get(script_index);
		script->value_short = value;
		*(long *)&script->primary_argument = index_a;
		script->type = 0x12;
		script->reference = index_b;
		script->second_reference = index_c;
		script->is_crouching = true;
	}
}

/* the actor's vehicle and what its steering remembers of the last tick; active is set for the driver */
struct s_actor_vehicle_speed_view
{
	byte unknown000[0x266];
	bool active;
	byte unknown267[5];
	long object_index;
	short mode;
	byte unknown272[0x658 - 0x272];
	real previous_strafing_throttle;
	byte unknown65c[0x674 - 0x65c];
	real previous_arc_throttle;
};

struct s_unit_forward_speed_view
{
	byte unknown000[0x354];
	real speed;
};

struct s_vehicle_speed_object_header
{
	byte unknown00[8];
	s_unit_forward_speed_view *object;
};

void object_set_velocity_along_axes(long object_index, real forward_speed, real left_speed, real up_speed);

/* Sets the vehicle's velocity along its forward axis and saves the signed speed as the script override.
   Steering modes 3 and 5 remember full forward or reverse throttle, or zero for speeds below 1.5 in
   either direction. */
// @retail 0x277680
void __stdcall command_script_set_vehicle_speed(real value)
{
	if (g_command_script_current_actor_index != NONE && g_command_script_current_index != NONE)
	{
		s_actor_vehicle_speed_view *actor = (s_actor_vehicle_speed_view *)actor_datum_get(g_command_script_current_actor_index);
		s_command_script *script = command_script_get(g_command_script_current_index);
		if (actor->active)
		{
			long object_index = actor->object_index;
			s_unit_forward_speed_view *unit = ((s_vehicle_speed_object_header *)g_object_headers->data)[object_index & 0xffff].object;
			object_set_velocity_along_axes(object_index, value, 0.0f, 0.0f);
			unit->speed = value;
			script->has_speed_override = true;
			script->speed_override = value;
			real direction;
			if (fabs(value) < 1.5f)
				direction = 0.0f;
			else
				direction = value > 0.0f ? 1.0 : -1.0;
			switch (actor->mode)
			{
			case 3:
				actor->previous_strafing_throttle = direction;
				break;
			case 5:
				actor->previous_arc_throttle = direction;
				break;
			}
		}
	}
}
