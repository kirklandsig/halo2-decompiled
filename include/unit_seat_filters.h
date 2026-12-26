/* Squads choose seats by type. Scripts filter seats by controls and occupancy. */

#ifndef UNIT_SEAT_FILTERS_H
#define UNIT_SEAT_FILTERS_H

/* The seat_type argument of unit_collect_filtered_seats. A seat without steering can still
   control a weapon. A passenger seat has neither control. */
enum
{
	_seat_filter_no_steering = 0,
	_seat_filter_weapon = 1,
	_seat_filter_passenger = 2,
	_seat_filter_steering = 3,
	_seat_filter_any_controls = 4
};

/* Occupancy zero accepts both empty and occupied seats. */
enum
{
	_seat_filter_occupied = 1,
	_seat_filter_empty = 2
};

/* The vehicle_seat_mode of s_squad_starting_location selects a seat type from the unit tag.
   Modes 1, 2 and 3 select actor seats of types 1, 2 and 5. Mode 3 skips existing vehicles.
   Modes 4 and 5 select types 3 and 4 for vehicles carried by another vehicle. */
enum
{
	k_actor_seat = 0, /* any nonzero type except the two for carried vehicles */
	k_mode_for_seat_type_1 = 1,
	k_mode_for_seat_type_2 = 2,
	k_mode_for_seat_type_5 = 3,
	k_mode_for_vehicle_seat_type_3 = 4,
	k_mode_for_vehicle_seat_type_4 = 5,
	k_spawn_vehicle_only = 6,
	k_spawn_actor_only = 7
};

struct s_object_seat;

/* Return the first free matching seat index, or NONE. Search up to 64 seats on the unit
   and its variant children, the units attached by its model variant.
   Mode 0 skips seat types 0, 3 and 4. Modes 1 through 5 require types 1, 2, 5, 3 and 4
   respectively. Other modes never match.
   Optionally write the seat owner on success and add all occupied seats to occupied_count,
   even those after the match. */
short __fastcall squad_find_available_seat(
	long object_index, short mode, long *selected_object, short *occupied_count);

/* Follow the squad's vehicle chain for the given palette entry. Return the seat owner on the least
   occupied vehicle with a match, first on ties. Write seat_index only on success. Failure returns NONE.
   Mode 3 (seat type 5) and mode 6 (vehicle only) skip the search and return NONE. */
long __fastcall squad_choose_vehicle_for_seat(
	long object_index, short palette_index, short mode, short *seat_index);

/* Return true if the scenario filters allow this seat. A filter_range of NONE allows every seat.
   Otherwise the low word gives the first filter and the high word gives the count.
   Test the seat bit in the first filter matching the owner's definition. No match rejects the seat. */
bool __fastcall unit_seat_is_allowed(long filter_range, long object_index, long seat_index);

/* Copy seats that pass the scenario, control and occupancy filters and return the number copied.
   Test up to 64 seats including variant children. Write at most maximum_count results. */
long __fastcall unit_collect_filtered_seats(
	long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results,
	long maximum_count);

#endif
