// @flags /O2 /Ob1 /arch:SSE /Gr
/* COMMAND_SCRIPT_TARGETING.CPP: what the command script being run looks at and aims at */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "command_scripts.h"
#include "command_script_targeting.h"
#include "squads.h"
#include <math.h>

/* the radii of something the command script being run does, squared */
// @retail 0x276d50
void command_script_start_player_follow(real a, real b, real c)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = 0x14;
		script->flagac = true;
		script->flagd0 = false;
		script->indexb0 = NONE;
		script->valueb4 = a * a;
		script->valueb8 = b * b;
		script->valuebc = c * c;
	}
}
inline void command_script_set_look(bool enable, short type, long index)
{
	long script_index = g_command_script_current_index;
	s_command_script *script = command_script_get(script_index);
	script->flag52 = enable;
	if (enable)
	{
		script->type54 = type;
		script->index58 = index;
		script->flag51 = false;
	}
}

inline void command_script_set_aim(bool enable, short type, long index)
{
	long script_index = g_command_script_current_index;
	s_command_script *script = command_script_get(script_index);
	script->flag46 = enable;
	if (enable)
	{
		script->type48 = type;
		script->index4c = index;
	}
}

// Sets the object and follow distances and lets the script continue once the target is in range.
// @retail 0x276c00
void command_script_start_object_follow(long object_index, real a, real b, real c)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = 0x14;
		script->flagac = true;
		script->flagd0 = false;
		script->indexb0 = object_index;
		script->valueb4 = a * a;
		script->valueb8 = b * b;
		script->valuebc = c * c;
		if (object_index != NONE)
		{
			s_command_script *look_script = command_script_get(script_index);
			look_script->flag52 = true;
			*(volatile bool *)&look_script->flag46 = false;
			*(volatile bool *)&look_script->flag51 = false;
			look_script->type54 = 1;
			look_script->index58 = object_index;
			s_command_script *aim_script = command_script_get(script_index);
			aim_script->flag46 = true;
			aim_script->type48 = 1;
			aim_script->index4c = object_index;
			look_script->flag50 = true;
			look_script->flag51 = true;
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
	script->flag52 = enable;
	if (enable)
	{
		script->flag46 = false;
		script->type54 = 1;
		script->index58 = object_index;
		script->flag51 = false;
	}
}

long actor_find_player_to_watch(long actor_index);
extern long g_command_script_current_actor_index;

/* a command script of the array read once into a local (retail keeps the
   array in ebp across the call to 276dd0) */
inline s_command_script *command_script_pool_get(s_record_pool *scripts, long index)
{
	return &((s_command_script *)scripts->data)[index & 0xffff];
}

/* points the command script being run (look and aim) at what its actor would
   look at (276dd0) */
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
				script->flag52 = true;
				script->type54 = 1;
				script->index58 = object_index;
				s_command_script *aim_script = command_script_pool_get(scripts, script_index);
				aim_script->flag46 = true;
				aim_script->type48 = 1;
				aim_script->index4c = object_index;
				script->flag51 = looking;
			}
			else
			{
				script->flag52 = looking;
				command_script_pool_get(scripts, script_index)->flag46 = looking;
			}
		}
		else
		{
			script->flag52 = looking;
			command_script_pool_get(scripts, script_index)->flag46 = looking;
		}
	}
}

/* points the aim of the command script being run at what its actor would
   look at (276dd0) */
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
				script->flag46 = true;
				script->type48 = 1;
				script->index4c = object_index;
				return;
			}
		}
		script->flag46 = false;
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
// Orders movement for a given distance along a heading and selects a facing direction from the angle.
// @retail 0x277120
void command_script_move_by_heading(real a, real b, real c)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->value8 = b;
		script->type = 4;
		script->index_a = NONE;
		script->valuec = a;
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
// Toggles scripted firing and sets the look target to the specified object when firing is enabled.
// @retail 0x2771d0
void command_script_fire_at_object(bool enable, long object_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->flag45 = enable;
		if (enable && object_index != NONE)
		{
			script->flag52 = true;
			script->type54 = 1;
			script->index58 = object_index;
			script->flag46 = false;
		}
	}
}

/* makes the command script being run wait a number of seconds */
// @retail 0x277250
void command_script_wait_seconds(real seconds)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = 0;
		script->value8 = (real)real_to_long(seconds * (real)g_game_time_globals->field_2_3);
	}
}

// Toggles scripted firing and sets the look target to the specified point when firing is enabled.
// @retail 0x277210
void command_script_fire_at_point(bool enable, long point_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->flag45 = enable;
		if (enable && point_index != NONE)
		{
			script->flag52 = true;
			script->type54 = 2;
			script->index58 = point_index;
			script->flag46 = false;
		}
	}
}

/* the names of something the command script being run does */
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
			script->name94 = g_command_script_animation_mode_table[index];
		else
			script->name94 = NONE;
	}
}

// Sets a formation order with a layout, an AI group and two point references.
// @retail 0x277620
void command_script_set_formation(short value, long index_a, long index_b, long index_c)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE && value >= 0 && value < 6)
	{
		s_command_script *script = command_script_get(script_index);
		script->value_short = value;
		*(long *)&script->value8 = index_a;
		script->type = 0x12;
		script->index_a = index_b;
		script->index_b = index_c;
		script->flag5c = true;
	}
}

struct s_actor_vehicle_speed_view
{
	byte unknown000[0x266];
	bool active;
	byte unknown267[5];
	long object_index;
	short mode;
	byte unknown272[0x658 - 0x272];
	real value658;
	byte unknown65c[0x674 - 0x65c];
	real value674;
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

/* sets the current actor's scripted speed and directional movement */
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
			script->flag64 = true;
			script->value68 = value;
			real direction;
			if (fabs(value) < 1.5f)
				direction = 0.0f;
			else
				direction = value > 0.0f ? 1.0 : -1.0;
			switch (actor->mode)
			{
			case 3:
				actor->value658 = direction;
				break;
			case 5:
				actor->value674 = direction;
				break;
			}
		}
	}
}
