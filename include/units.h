/* The seats of units: what a unit's tag says about them, and the functions that list them and look up who
   sits in one. A seat is a place in a vehicle, or on another unit, that a unit can take. */

#ifndef UNITS_H
#define UNITS_H

struct s_seat_definition_flags
{
	dword unknown0 : 2;
	dword can_steer : 1;
	dword controls_weapon : 1;
	dword unknown4 : 7;
	dword is_boarding_seat : 1;
	dword bit12 : 1;
	dword unknown13 : 19;
};

/* Each seat occupies 0xb0 bytes in the unit tag. */
struct s_unit_seat_definition
{
	s_seat_definition_flags flags;
	long label;
	byte unknown08[0x44 - 0x8];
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
	byte unknown60[0xb0 - 0x60];
};
typedef char assert_unit_seat_definition_size[(sizeof(s_unit_seat_definition) == 0xb0) ? 1 : -1];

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
