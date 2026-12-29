/* Describes the seats of units as the tags define them, finds seats and riders and marks units as active.
   A unit is a biped or a vehicle, and both can carry riders. A seat defines how to enter, what the
   rider can control and where the camera sits. A controller (a player, an actor or an actor slot)
   makes unit_set_active mark a living unit active. Recorded playback can clear that flag. */

#ifndef UNITS_H
#define UNITS_H

#include "layout_checks.h"
#include "real_math_types.h"
#include "tag_links.h"

/* How a rough ride affects the rider. The seat scales rider acceleration along forward, left and up.
   Above action_limit on any axis, the rider cannot start actions such as a reload. Above attach_limit
   on any axis, the game requests immediate exit except on distributed clients.
   A nonpositive limit disables that test. */
struct s_unit_seat_acceleration
{
	vector3f axis_scale;
	real action_limit;
	real attach_limit;
};
CHECK_OFFSET(s_unit_seat_acceleration, action_limit, 0xc);
CHECK_OFFSET(s_unit_seat_acceleration, attach_limit, 0x10);
CHECK_SIZE(s_unit_seat_acceleration, 0x14);

/* A unit or one of its seats supplies the camera markers and pitch limits. */
struct s_unit_definition_camera
{
	long camera_marker_name;
	long camera_submerged_marker_name;
	real pitch_auto_level; /* Target pitch in radians. */
	real_bounds vertical_aim_bounds; /* Radians. Two zeroes leave the default limits in place. */
	s_tag_array camera_tracks; /* Tag references. */
};
CHECK_SIZE(s_unit_definition_camera, 0x1c);

/* What the rider of a seat can control, who may take the seat and which camera it uses. */
struct s_seat_definition_flags
{
	dword hides_rider : 1;
	dword unknown1 : 1;
	dword can_steer : 1;
	dword controls_weapon : 1;
	dword uses_third_person_camera : 1; /* Selects the following camera. A driver looks from the vehicle's center of mass. */
	dword allows_weapons : 1; /* The rider may use personal weapons. */
	dword uses_transition_camera : 1; /* Switches to the following camera during entry and exit. */
	dword uses_camera_marker : 1;
	dword unknown8 : 1;
	dword requires_driver : 1;
	dword unknown10 : 1;
	dword is_boarding_seat : 1;
	dword interrupts_fire_on_acceleration : 1;
	dword takes_target_seat : 1; /* When boarding ends, the boarder tries to take boarding_target_seat instead of leaving. */
	dword requires_enemy : 1; /* A boarding seat without a target seat needs an enemy aboard. */
	dword opens_and_closes : 1;
	dword excludes_players : 1;
	dword excludes_nonplayers : 1;
	dword player_gunner : 1; /* A player in this seat can serve as gunner. */
	dword hides_rider_by_region : 1;
	dword unknown20 : 12;
};
CHECK_SIZE(s_seat_definition_flags, 4);

/* s_unit_seat_definition::squad_seat_type: what a squad may put in the seat. A squad asks for a type by the modes of
   unit_seat_filters.h. Cargo is a vehicle that a transport carries. */
enum e_squad_seat_type
{
	_squad_seat_none = 0, /* squads never use the seat */
	_squad_seat_passenger = 1,
	_squad_seat_gunner = 2,
	_squad_seat_small_cargo = 3, /* a vehicle whose ai_hazard_rank (vehicle_tag_definition.h) is zero */
	_squad_seat_large_cargo = 4, /* a vehicle of any other rank */
	_squad_seat_driver = 5
};

/* One seat in the unit definition. Its label names the animation mode a rider needs unless
   the rider is a vehicle. */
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
	real inverted_exit_delay; /* Seconds upside down before forced exit. A nonpositive value uses 0.55 seconds. */
	s_unit_seat_acceleration acceleration;
	real combat_strength;
	short squad_seat_type; /* e_squad_seat_type */
	short boarding_target_seat; /* Seat to board, or NONE for no specific target. */
	byte unknown40[4];
	/* These rates are in degrees per second at full stick deflection. The seated unit's parent
	   supplies the speed used to blend each pair. The player's setting applies on an axis unless
	   at least one rate on that axis is positive. */
	real blend_yaw_lower;
	real blend_yaw_upper;
	real blend_pitch_lower;
	real blend_pitch_upper;
	/* Speeds in world units per second. The blend fraction runs from 0 to 1 between them,
	   starting at 0 if the upper speed is no greater than the lower. A nonzero blend_power
	   raises the fraction to that power. */
	real blend_speed_lower;
	real blend_speed_upper;
	real blend_power;
	s_unit_definition_camera camera_settings;
	s_tag_array new_hud_interfaces; /* HUD layout tag references for this seat. */
	long entry_message;
	real minimum_yaw; /* Radians from the seat marker's heading. Two zeroes leave yaw unrestricted. */
	real maximum_yaw;
	byte unknown90[0x98 - 0x90];
	real entry_distance; /* The rider's eyes must be strictly closer than this many world units to an entry marker. */
	real maximum_approach_angle; /* Radians between the marker's forward axis and the direction to the rider's eyes. */
	real maximum_aim_angle; /* Radians between the rider's aim and the direction from the eyes to the marker. */
	real maximum_relative_speed; /* World units per second. */
	byte unknowna8[4];
	long affected_part_index; /* Damage region controlling rider visibility, or NONE. */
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
CHECK_OFFSET(s_unit_seat_definition, new_hud_interfaces, 0x7c);
CHECK_OFFSET(s_unit_seat_definition, entry_message, 0x84);
CHECK_OFFSET(s_unit_seat_definition, minimum_yaw, 0x88);
CHECK_OFFSET(s_unit_seat_definition, maximum_yaw, 0x8c);
CHECK_OFFSET(s_unit_seat_definition, entry_distance, 0x98);
CHECK_OFFSET(s_unit_seat_definition, maximum_approach_angle, 0x9c);
CHECK_OFFSET(s_unit_seat_definition, maximum_aim_angle, 0xa0);
CHECK_OFFSET(s_unit_seat_definition, maximum_relative_speed, 0xa4);
CHECK_OFFSET(s_unit_seat_definition, affected_part_index, 0xac);
CHECK_SIZE(s_unit_seat_definition, 0xb0);

/* One seat that unit_collect_seats found. seat_index counts within the owner of the seat, which is object_index.
   That is the unit asked about or one of its variant children, the units that its model variant attaches to it. */
struct s_object_seat
{
	long object_index;
	short seat_index;
	byte unknown6[2];
	s_unit_seat_definition *definition;
};

/* Adds the seats of living units to the list, those of the owner before those of its variant children.
   Starts at *count, updates it for each entry and stops at maximum_count. */
void __stdcall unit_collect_seats(long object_index, s_object_seat *seats, short *count, short maximum_count);

/* Tells whether unit_index can ride in the given seat of object_index. A missing seat returns false.
   A vehicle can take any existing seat. Other riders need an animation mode named by the seat's label.
   Finding the mode also requests its resources. */
bool unit_is_seat_compatible(long unit_index, long object_index, short seat_index);

/* Returns the seated unit's index or NONE if the seat is empty.
   A seat_index of NONE finds the first unseated child unit, or NONE if there is none. */
long unit_seat_find_seated_child(long unit_index, short seat_index);

/* Tells whether the unit is active (see unit_set_active). */
bool __fastcall unit_is_active(long unit_index);

/* Sets the unit's active and controlled flags to the value of active.
   A player's input reaches only an active unit. Without the controlled flag, a unit's own controls
   are reset on each update unless it wanders.
   A player, actor or actor slot forces both flags on. Death takes precedence and forces both off.
   The function then updates which weapons count as held by a player and checks the driver and gunner. */
void __stdcall unit_set_active(long unit_index, bool active);

#endif
