/* Finds seats in vehicles and other units. Squads choose seats by type when they place their members.
   Scripts filter seats by controls and occupancy. */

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

/* The modes by which a squad asks for a seat. A starting location gives one as its vehicle_seat_mode. Each selects
   seats by their squad_seat_type in the unit tag, whose values are e_squad_seat_type in unit_seat_filters.cpp. */
enum
{
	k_actor_seat = 0, /* any nonzero type except the two for carried vehicles */
	k_actor_mode_1 = 1,
	k_actor_mode_2 = 2,
	k_actor_new_vehicle_mode = 3, /* the squad makes a new vehicle even if an earlier one has a free seat */
	k_carry_zero_rank_vehicle = 4, /* types 3 and 4 hold vehicles that another vehicle carries */
	k_carry_nonzero_rank_vehicle = 5,
	k_spawn_vehicle_only = 6, /* the location places a vehicle without an actor */
	k_spawn_actor_only = 7 /* and here an actor without a vehicle */
};

struct s_object_seat;

/* Returns the index of the first free seat that suits the mode, or NONE. Searches up to 64 seats on the unit
   and its variant children, the units attached by its model variant.
   k_actor_seat looks for a seat for an actor. It skips type 0 and the types 3 and 4 for carried vehicles.
   Modes 1 and 2 require types 1 and 2 respectively. Mode 3 requires type 5.
   Modes 4 and 5 require types 3 and 4 respectively. Modes 6 and 7 never match.
   selected_object, if supplied, receives the seat owner on success. occupied_count, if supplied, grows by
   the number of occupied seats, even those after the match. */
short __fastcall squad_find_available_seat(
	long object_index, short mode, long *selected_object, short *occupied_count);

/* Finds a free seat in a chain of a squad's vehicles and returns the unit that owns it, or NONE.
   object_index is the first vehicle of the chain. A squad being placed passes the ones it has made so far.
   Only vehicles of the given palette entry count.
   The least occupied vehicle with a match wins, the first on ties. Writes seat_index only on success.
   k_actor_new_vehicle_mode and k_spawn_vehicle_only skip the search and return NONE. */
long __fastcall squad_choose_vehicle_for_seat(
	long object_index, short palette_index, short mode, short *seat_index);

/* Returns true if the scenario filters allow this seat. A filter_range of NONE allows every seat.
   Otherwise the low word gives the first filter and the high word gives the count.
   The first filter for the owner's definition has a bit for each seat. Without such a filter the seat is refused. */
bool __fastcall unit_seat_is_allowed(long filter_range, long object_index, long seat_index);

/* Copies the seats that pass the scenario, control and occupancy filters and returns the number copied.
   Tests up to 64 seats including those of variant children. Writes at most maximum_count results. */
long __fastcall unit_collect_filtered_seats(
	long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results,
	long maximum_count);

#endif
