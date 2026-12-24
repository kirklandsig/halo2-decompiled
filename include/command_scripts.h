/* The record of a command script, the script that gives one actor its orders, as the script commands write
   it, and the index of the script that is being run. command_scripts.cpp runs the scripts. */

#ifndef COMMAND_SCRIPTS_H
#define COMMAND_SCRIPTS_H

#include "base_definitions.h"
#include "globals.h"

/* Each record in g_command_scripts holds the current order from type through second_reference.
   See s_cs_order in command_scripts.cpp for the order types. The remaining fields track the queue,
   joint script, settings and follow order. Target type 1 denotes an object and type 2 a script point.
   The script's look target directs the actor's aim and its aim target directs the actor's gaze. */
struct s_command_script
{
	byte unknown00[4];
	short type;
	short value_short;
	real primary_argument;
	real secondary_argument;
	byte unknown10[0x28 - 0x10];
	long reference;
	long second_reference;
	byte unknown30[4];
	long name_index;
	byte unknown38[4];
	long next_index;
	long joint_index;
	byte unknown44;
	bool is_firing;
	bool has_aim_target;
	byte unknown47;
	short aim_target_type;
	byte unknown4a[2];
	long aim_target_index;
	bool should_face_target;
	bool lowers_weapon;
	bool has_look_target;
	byte unknown53;
	short look_target_type;
	byte unknown56[2];
	long look_target_index;
	bool is_crouching;
	byte unknown5d[3];
	real crouch_speed;
	bool has_speed_override;
	byte unknown65[3];
	real speed_override;
	bool overrides_flight_turn;
	byte unknown6d[3];
	real flight_turn_scale;
	bool is_boosting;
	bool ignores_obstacles;
	bool retries_path;
	byte unknown77[2];
	bool ends_on_alert;
	bool ends_on_damage;
	byte unknown7b;
	short alert_limit;
	byte unknown7e;
	bool allows_targeting;
	bool allows_looking;
	bool allows_movement;
	bool allows_vocalizations;
	bool suppresses_vocalizations;
	short alertness_override;
	bool has_style_override;
	byte unknown87;
	long style_index;
	byte unknown8c[0x94 - 0x8c];
	long animation_mode_name;
	byte unknown98[0xac - 0x98];
	bool is_follow_pending;
	byte unknownad[3];
	long follow_target_index;
	real stop_distance_squared;
	real acquisition_radius_squared;
	real follow_radius_squared;
	byte unknownc0[0xd0 - 0xc0];
	bool waits_for_arrival;
	byte unknownd1[3];
};

/* This is the index of the script whose thread is running, or NONE. */
extern long g_command_script_current_index;

inline s_command_script *command_script_get(long index)
{
	return &((s_command_script *)g_command_scripts->data)[index & 0xffff];
}

#endif
