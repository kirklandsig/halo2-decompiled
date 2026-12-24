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
	/* the rider's look limits in degrees, blended from the lower to the upper
	   value by the speed of the vehicle the seat belongs to */
	real blend_yaw_lower;
	real blend_yaw_upper;
	real blend_pitch_lower;
	real blend_pitch_upper;
	/* the speeds the blend runs over, and the power applied to its fraction */
	real blend_speed_lower;
	real blend_speed_upper;
	real blend_power;
	byte unknown60[0xb0 - 0x60];
};
typedef char assert_unit_seat_definition_size[(sizeof(s_unit_seat_definition) == 0xb0) ? 1 : -1];

/* the seats unit_collect_seats lists: an object, one of its seats and the
   seat's definition */
struct s_object_seat
{
	long object_index;
	short seat_index;
	byte unknown6[2];
	s_unit_seat_definition *definition;
};

/* lists the seats of an object and of the units riding it */
void __stdcall unit_collect_seats(long object_index, s_object_seat *seats, short *count, short maximum_count);
/* whether the unit may take the seat of the object */
bool unit_is_seat_compatible(long unit_index, long object_index, short seat_index);
long unit_seat_find_seated_child(long unit_index, short seat_index);

#endif
