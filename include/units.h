/* The seats of units: what a unit's tag says about them, and the functions that list them and look up who
   sits in one. A seat is a place in a vehicle, or on another unit, that a unit can take. */

#ifndef UNITS_H
#define UNITS_H

/* the flags of a seat of a unit's tag */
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

/* a seat of a unit's tag (0xb0 bytes) */
struct s_unit_seat_definition
{
	s_seat_definition_flags flags;
	long label;
	byte unknown08[0x44 - 0x8];
	/* how fast the rider's stick turns the view, in degrees per second. The speed of the unit that the seat
	   belongs to blends each from the lower to the upper value. When both values of an axis are 0, the
	   player's own setting counts. */
	real blend_yaw_lower;
	real blend_yaw_upper;
	real blend_pitch_lower;
	real blend_pitch_upper;
	/* the speeds between which the blend runs, and the power its fraction is raised to (0 for none) */
	real blend_speed_lower;
	real blend_speed_upper;
	real blend_power;
	byte unknown60[0xb0 - 0x60];
};
typedef char assert_unit_seat_definition_size[(sizeof(s_unit_seat_definition) == 0xb0) ? 1 : -1];

/* an entry of the list that unit_collect_seats makes: an object, one of its seats and its definition */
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
/* whether the object has this seat and the unit has the animations for it */
bool unit_is_seat_compatible(long unit_index, long object_index, short seat_index);
/* the unit that sits in the seat, or NONE */
long unit_seat_find_seated_child(long unit_index, short seat_index);

#endif
