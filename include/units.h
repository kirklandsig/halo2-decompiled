/* The seats of units: what a unit's tag says about them, and the functions that list them and look up who
   sits in one. A seat is a place in a vehicle, or on another unit, that a unit can take. */

#ifndef UNITS_H
#define UNITS_H

#include "layout_checks.h"
#include "real_math_types.h"
#include "tag_links.h"

// Project acceleration onto forward, left and up. Either limit can be disabled with zero.
struct s_unit_seat_acceleration
{
	vector3f axis_scale;
	real action_limit;
	real attach_limit;
};
CHECK_OFFSET(s_unit_seat_acceleration, action_limit, 0xc);
CHECK_OFFSET(s_unit_seat_acceleration, attach_limit, 0x10);
CHECK_SIZE(s_unit_seat_acceleration, 0x14);

// A rider uses the seat camera in place of the one on the unit.
struct s_unit_definition_camera
{
	long camera_marker_name;                            /* +0x00 */
	long camera_submerged_marker_name;                  /* +0x04 */
	real pitch_auto_level;                              /* +0x08 */
	real_bounds vertical_aim_bounds;                            /* +0x0c */
	s_tag_array camera_tracks;                          /* +0x14, tag references */
};
CHECK_SIZE(s_unit_definition_camera, 0x1c);

struct s_seat_definition_flags
{
	dword unknown0 : 2;
	dword can_steer : 1;
	dword controls_weapon : 1;
	dword uses_vehicle_center : 1;
	dword unknown5 : 2;
	dword uses_camera_marker : 1;
	dword unknown8 : 3;
	dword is_boarding_seat : 1;
	dword bit12 : 1;
	dword unknown13 : 19;
};

/* Each seat occupies 0xb0 bytes in the unit tag. */
struct s_unit_seat_definition
{
	union
	{
		s_seat_definition_flags flags;
		dword flag_bits;
		byte flags_low;
	};
	long label;
	long marker_name;
	long entry_marker_name;
	long grenade_marker_name;
	long grenade_message;
	long boarding_message;
	real flinch_weight;
	real inverted_exit_delay;
	s_unit_seat_acceleration acceleration;
	real combat_strength;
	short squad_seat_type;  // Matched against the squad placement mode.
	short boarding_target_seat;
	byte unknown40[4];
	/* These rates are in degrees per second at full stick deflection. The seated unit's parent
	   supplies the speed used to blend each pair. The player's setting applies on an axis unless
	   at least one rate on that axis is positive. */
	real blend_yaw_lower;
	real blend_yaw_upper;
	real blend_pitch_lower;
	real blend_pitch_upper;
	/* The blend fraction runs from 0 to 1 between these speeds. A nonzero blend_power raises
	   the fraction to that power. */
	real blend_speed_lower;
	real blend_speed_upper;
	real blend_power;
	s_unit_definition_camera camera_settings;
	byte unknown7c[0x84 - 0x7c];
	long entry_message;
	real minimum_yaw;
	real maximum_yaw;
	byte unknown90[0x98 - 0x90];
	real entry_distance;
	real maximum_approach_angle;
	real maximum_aim_angle;
	real maximum_relative_speed;
	byte unknowna8[4];
	long affected_part_index;
};
CHECK_OFFSET(s_unit_seat_definition, marker_name, 0x8);
CHECK_OFFSET(s_unit_seat_definition, entry_marker_name, 0xc);
CHECK_OFFSET(s_unit_seat_definition, grenade_marker_name, 0x10);
CHECK_OFFSET(s_unit_seat_definition, grenade_message, 0x14);
CHECK_OFFSET(s_unit_seat_definition, boarding_message, 0x18);
CHECK_OFFSET(s_unit_seat_definition, flinch_weight, 0x1c);
CHECK_OFFSET(s_unit_seat_definition, inverted_exit_delay, 0x20);
CHECK_OFFSET(s_unit_seat_definition, acceleration, 0x24);
CHECK_OFFSET(s_unit_seat_definition, combat_strength, 0x38);
CHECK_OFFSET(s_unit_seat_definition, squad_seat_type, 0x3c);
CHECK_OFFSET(s_unit_seat_definition, boarding_target_seat, 0x3e);
CHECK_OFFSET(s_unit_seat_definition, camera_settings, 0x60);
CHECK_OFFSET(s_unit_seat_definition, entry_message, 0x84);
CHECK_OFFSET(s_unit_seat_definition, minimum_yaw, 0x88);
CHECK_OFFSET(s_unit_seat_definition, maximum_yaw, 0x8c);
CHECK_OFFSET(s_unit_seat_definition, entry_distance, 0x98);
CHECK_OFFSET(s_unit_seat_definition, maximum_approach_angle, 0x9c);
CHECK_OFFSET(s_unit_seat_definition, maximum_aim_angle, 0xa0);
CHECK_OFFSET(s_unit_seat_definition, maximum_relative_speed, 0xa4);
CHECK_OFFSET(s_unit_seat_definition, affected_part_index, 0xac);
CHECK_SIZE(s_unit_seat_definition, 0xb0);

/* Each entry from unit_collect_seats identifies the object that owns the seat. */
struct s_object_seat
{
	long object_index;
	short seat_index;
	byte unknown6[2];
	s_unit_seat_definition *definition;
};

/* Adds the seats of an object to the list, and those of the units attached to it as parts of its variant.
   count is the number of entries in the list before and after. */
void __stdcall unit_collect_seats(long object_index, s_object_seat *seats, short *count, short maximum_count);

/* The seat must exist. Only vehicles can skip the check for a matching animation mode. */
bool unit_is_seat_compatible(long unit_index, long object_index, short seat_index);

/* Returns the seated unit's index or NONE if the seat is empty. */
long unit_seat_find_seated_child(long unit_index, short seat_index);

/* Flag 0 of a unit tells that it is active (see unit_set_active). */
bool __fastcall unit_is_active(long unit_index);

/* Death forces flags 0 and 1 off even if the unit has an actor, an actor slot or a player. */
void __stdcall unit_set_active(long unit_index, bool active);

#endif
