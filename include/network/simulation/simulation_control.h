/* Players and actors (characters run by the AI) send one tick of controls at a time. A separate
   report carries the motion of the player's unit or the vehicle it drives. */

#ifndef SIMULATION_CONTROL_H
#define SIMULATION_CONTROL_H

#include "simulation_aim_target.h"
#include "unit_weapon_set.h"
#include "layout_checks.h"
#include "weapons.h"
#include "unit_object_type.h"

/* The packet compresses four action buttons into the low bits of one word. */
enum
{
	k_packet_crouch = 1,
	k_packet_jump = 2,
	k_packet_boost = 4,
	k_packet_lower_weapon = 8
};

/* The player action and unit controls use the same button positions. The replicated bits hold the trigger
   states that a control packet brings for each hand. The weapon takes them as a remote request to sustain
   fire or charge, apart from the button presses on this machine. */
enum
{
	k_control_crouch = 1,
	k_control_jump = 2,
	k_control_boost = k_unit_boost_button,
	k_control_lower_weapon = 0x4000,
	k_main_replicated_primary = 0x40000,
	k_main_replicated_secondary = 0x80000,
	k_offhand_replicated_primary = 0x800000,
	k_offhand_replicated_secondary = 0x1000000,
	k_main_dry_fire = 0x40000000
};

#define k_offhand_dry_fire 0x80000000

/* The two hands of a packet, and its four triggers in the order in which trigger_flags holds them. */
enum
{
	_control_main_hand = 0,
	_control_offhand = 1,
	_packet_main_primary = 0,
	_packet_main_secondary = 1,
	_packet_offhand_primary = 2,
	_packet_offhand_secondary = 3
};

/* One tick of controls for a player or an actor. The weapons share one aim target.
   Each hand reports its triggers separately, but only one dry fire (a rejected shot attempt).
   The byte views let the receiver read the flags in packet order. s_player_input_state in
   real_math_validity.cpp checks only the prefix through zoom_level, grouping the facing angles
   and throttle into pairs. */
struct s_simulation_control_packet
{
	union
	{
		real facing_yaw; /* radians, 0 to 2 pi */
		long facing_yaw_bits;
	};
	union
	{
		real facing_pitch; /* radians, -pi to pi on the wire, only -pi/2 to pi/2 accepted */
		long facing_pitch_bits;
	};
	union
	{
		real throttle_i; /* i is forward, j is left, each from -1 to 1 */
		long throttle_i_bits;
	};
	union
	{
		real throttle_j;
		long throttle_j_bits;
	};
	union
	{
		word buttons;
		byte low_buttons;
	};
	s_unit_weapon_set weapons;
	short zoom_level; /* NONE or a magnification step from 0 to 2 on the wire */
	union
	{
		bool trigger_active[k_unit_hand_count][k_weapon_trigger_slots];
		bool triggers[k_unit_hand_count * k_weapon_trigger_slots];
		byte trigger_flags[k_unit_hand_count * k_weapon_trigger_slots];
	};
	bool send_aim_target; /* the target itself can still be absent */
	byte unknown1d[0x3];
	s_entity_aim_target aim_target;
	union
	{
		bool did_dry_fire[k_unit_hand_count];
		byte dry_fire[k_unit_hand_count];
	};
	bool shows_on_motion_sensor; /* The player's unit moves fast enough to show on the motion sensor. */
	byte unknown33[0x1];
};
CHECK_SIZE(s_simulation_control_packet, 0x34);
CHECK_OFFSET(s_simulation_control_packet, facing_yaw, 0x0);
CHECK_OFFSET(s_simulation_control_packet, facing_yaw_bits, 0x0);
CHECK_OFFSET(s_simulation_control_packet, facing_pitch, 0x4);
CHECK_OFFSET(s_simulation_control_packet, facing_pitch_bits, 0x4);
CHECK_OFFSET(s_simulation_control_packet, throttle_i_bits, 0x8);
CHECK_OFFSET(s_simulation_control_packet, throttle_i, 0x8);
CHECK_OFFSET(s_simulation_control_packet, throttle_j_bits, 0xc);
CHECK_OFFSET(s_simulation_control_packet, throttle_j, 0xc);
CHECK_OFFSET(s_simulation_control_packet, buttons, 0x10);
CHECK_OFFSET(s_simulation_control_packet, low_buttons, 0x10);
CHECK_OFFSET(s_simulation_control_packet, weapons, 0x12);
CHECK_OFFSET(s_simulation_control_packet, zoom_level, 0x16);
CHECK_OFFSET(s_simulation_control_packet, trigger_active, 0x18);
CHECK_OFFSET(s_simulation_control_packet, trigger_flags, 0x18);
CHECK_OFFSET(s_simulation_control_packet, triggers, 0x18);
CHECK_OFFSET(s_simulation_control_packet, send_aim_target, 0x1c);
CHECK_OFFSET(s_simulation_control_packet, aim_target, 0x20);
CHECK_OFFSET(s_simulation_control_packet, did_dry_fire, 0x30);
CHECK_OFFSET(s_simulation_control_packet, dry_fire, 0x30);
CHECK_OFFSET(s_simulation_control_packet, shows_on_motion_sensor, 0x32);

/* Reports the world position and orientation of the unit or vehicle it drives and the root's velocities.
   s_player_motion_state in real_math_validity.cpp reads position as a vector to check its components. */
struct s_player_object_motion
{
	long entity_identifier;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity; /* world units per second */
	vector3f angular_velocity; /* radians per second */
};
CHECK_SIZE(s_player_object_motion, 0x40);
CHECK_OFFSET(s_player_object_motion, entity_identifier, 0);
CHECK_OFFSET(s_player_object_motion, position, 0x4);
CHECK_OFFSET(s_player_object_motion, forward, 0x10);
CHECK_OFFSET(s_player_object_motion, up, 0x1c);
CHECK_OFFSET(s_player_object_motion, linear_velocity, 0x28);
CHECK_OFFSET(s_player_object_motion, angular_velocity, 0x34);

#endif
