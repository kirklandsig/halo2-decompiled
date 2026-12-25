#ifndef SIMULATION_CONTROL_H
#define SIMULATION_CONTROL_H

#include "simulation_aim_target.h"
#include "unit_weapon_set.h"
#include "layout_checks.h"

/* A player or actor sends 0x34 bytes of control. The first 24 hold facing, throttle, buttons,
   the weapon set and zoom. active marks charging or fully charged triggers and held fire requests
   for barrels that fire locally without an event. relevance holds the optional aim target, consumed
   records dry fire for each hand and the last flag reports motion sensor activity. */
struct s_weapon_activity_result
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
		bool active[2][2];
		byte trigger_flags[4];
	};
	bool update_relevance;
	byte unknown1d[0x3];
	s_aim_target_result relevance;
	union
	{
		bool consumed[2];
		byte dry_fire[2];
	};
	byte motion_sensor_active;
	byte unknown33[0x1];
};
CHECK_SIZE(s_weapon_activity_result, 0x34);
CHECK_OFFSET(s_weapon_activity_result, facing_yaw, 0x0);
CHECK_OFFSET(s_weapon_activity_result, facing_yaw_bits, 0x0);
CHECK_OFFSET(s_weapon_activity_result, facing_pitch, 0x4);
CHECK_OFFSET(s_weapon_activity_result, facing_pitch_bits, 0x4);
CHECK_OFFSET(s_weapon_activity_result, throttle_i_bits, 0x8);
CHECK_OFFSET(s_weapon_activity_result, throttle_j_bits, 0xc);
CHECK_OFFSET(s_weapon_activity_result, buttons, 0x10);
CHECK_OFFSET(s_weapon_activity_result, low_buttons, 0x10);
CHECK_OFFSET(s_weapon_activity_result, weapons, 0x12);
CHECK_OFFSET(s_weapon_activity_result, zoom_level, 0x16);
CHECK_OFFSET(s_weapon_activity_result, zoom_bits, 0x16);
CHECK_OFFSET(s_weapon_activity_result, active, 0x18);
CHECK_OFFSET(s_weapon_activity_result, trigger_flags, 0x18);
CHECK_OFFSET(s_weapon_activity_result, update_relevance, 0x1c);
CHECK_OFFSET(s_weapon_activity_result, relevance, 0x20);
CHECK_OFFSET(s_weapon_activity_result, consumed, 0x30);
CHECK_OFFSET(s_weapon_activity_result, dry_fire, 0x30);
CHECK_OFFSET(s_weapon_activity_result, motion_sensor_active, 0x32);

#endif
