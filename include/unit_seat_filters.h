/* Squads choose seats by type. Scripts filter seats by controls and occupancy. Swarms supply
   launch velocity and handle the end of a creature animation. */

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

struct s_object_seat;
union point3f;

/* Mode 0 skips seat types 0, 3 and 4. Modes 1 through 5 require types 1, 2, 5, 3 and 4
   respectively. Other modes never match.
   Return the first free matching seat index, or NONE. Search up to 64 seats,
   including variant children. Optionally write the seat owner on success and add all occupied
   seats to occupied_count, even those after the match. */
short __fastcall squad_find_available_seat(
	long object_index, short mode, long *selected_object, short *occupied_count);

/* Follow the squad's vehicle chain for the given palette entry. Return the seat owner on the least
   occupied vehicle with a match, first on ties. Write seat_index only on success. Failure returns NONE.
   Mode 3 (seat type 5) and mode 6 (vehicle only) skip the search and return NONE. */
long __fastcall squad_choose_vehicle_for_seat(
	long object_index, short palette_index, short mode, short *seat_index);

/* The low word of filter_range gives the first scenario filter and the high word the count.
   Test the seat bit in the first filter matching the owner's definition. No match rejects
   the seat. A filter_range of NONE allows every seat. */
bool __fastcall unit_seat_is_allowed(long filter_range, long object_index, long seat_index);

/* Return the number written, up to maximum_count. Test up to 64 seats including variant children. */
long __fastcall unit_collect_filtered_seats(
	long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results,
	long maximum_count);

/* Consume a pending swarm launch and write its velocity once. Otherwise return false. */
bool __fastcall creature_get_pending_launch_velocity(long object_index, point3f *velocity);

/* A swarm creature can revive the dead biped it rides and try to give it an actor.
   The swarm removes the creature even if actor creation fails. The stance and set are ignored. */
void __fastcall creature_on_animation_end(long object_index, long active_stance, long current_set);

#endif
