#ifndef SIMULATION_CONTROL_H
#define SIMULATION_CONTROL_H

#include "simulation_aim_target.h"
#include "unit_weapon_set.h"
#include "layout_checks.h"

#include "weapons.h"
#include "unit_object_type.h"

// The packet compresses four action buttons into the low bits of one word.
enum
{
	k_packet_crouch = 1,
	k_packet_jump = 2,
	k_packet_boost = 4,
	k_packet_lower_weapon = 8
};

// The player action and unit controls use the same button positions.
enum
{
	k_control_crouch = 1,
	k_control_jump = 2,
	k_control_boost = 0x800,
	k_control_lower_weapon = 0x4000,
	k_main_replicated_primary = 0x40000,
	k_main_replicated_secondary = 0x80000,
	k_offhand_replicated_primary = 0x800000,
	k_offhand_replicated_secondary = 0x1000000,
	k_main_dry_fire = 0x40000000
};

#define k_offhand_dry_fire 0x80000000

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
   Each hand reports its triggers separately but only one dry fire. The byte views
   let the receiver read the flags in packet order. */
struct s_simulation_control_packet
{
	union
	{
		real facing_yaw;
		long facing_yaw_bits;
	};
	union
	{
		real facing_pitch;
		long facing_pitch_bits;
	};
	long throttle_i_bits;
	long throttle_j_bits;
	union
	{
		word buttons;
		byte low_buttons;
	};
	s_unit_weapon_set weapons;
	union
	{
		short zoom_level;
		word zoom_bits;
	};
	union
	{
		bool trigger_active[k_unit_hand_count][k_weapon_trigger_slots];
		byte trigger_flags[k_unit_hand_count * k_weapon_trigger_slots];
	};
	bool send_aim_target;
	byte unknown1d[0x3];
	s_aim_target_result aim_target;
	union
	{
		bool did_dry_fire[k_unit_hand_count];
		byte dry_fire[k_unit_hand_count];
	};
	byte motion_sensor_active;
	byte unknown33[0x1];
};
CHECK_SIZE(s_simulation_control_packet, 0x34);
CHECK_OFFSET(s_simulation_control_packet, facing_yaw, 0x0);
CHECK_OFFSET(s_simulation_control_packet, facing_yaw_bits, 0x0);
CHECK_OFFSET(s_simulation_control_packet, facing_pitch, 0x4);
CHECK_OFFSET(s_simulation_control_packet, facing_pitch_bits, 0x4);
CHECK_OFFSET(s_simulation_control_packet, throttle_i_bits, 0x8);
CHECK_OFFSET(s_simulation_control_packet, throttle_j_bits, 0xc);
CHECK_OFFSET(s_simulation_control_packet, buttons, 0x10);
CHECK_OFFSET(s_simulation_control_packet, low_buttons, 0x10);
CHECK_OFFSET(s_simulation_control_packet, weapons, 0x12);
CHECK_OFFSET(s_simulation_control_packet, zoom_level, 0x16);
CHECK_OFFSET(s_simulation_control_packet, zoom_bits, 0x16);
CHECK_OFFSET(s_simulation_control_packet, trigger_active, 0x18);
CHECK_OFFSET(s_simulation_control_packet, trigger_flags, 0x18);
CHECK_OFFSET(s_simulation_control_packet, send_aim_target, 0x1c);
CHECK_OFFSET(s_simulation_control_packet, aim_target, 0x20);
CHECK_OFFSET(s_simulation_control_packet, did_dry_fire, 0x30);
CHECK_OFFSET(s_simulation_control_packet, dry_fire, 0x30);
CHECK_OFFSET(s_simulation_control_packet, motion_sensor_active, 0x32);

#endif
