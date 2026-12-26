/* Squads choose seats by type. Scripts filter seats by controls and occupancy. Swarms supply
   launch velocity and handle the end of a creature animation. */

#ifndef UNIT_SEAT_FILTERS_H
#define UNIT_SEAT_FILTERS_H

/* First select the controls available to the rider. */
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

/* Return the first free seat matching the squad placement mode, or NONE. Search up to 64 seats,
   including variant children. Optionally write the seat owner on success and add all occupied
   seats to occupied_count, even those after the match. */
short __fastcall squad_find_available_seat(
	long object_index, short mode, long *selected_object, short *occupied_count);

/* Follow the squad's vehicle chain for the given palette entry. Return the seat owner on the least
   occupied vehicle with a match, first on ties. Write seat_index only on success. Failure returns NONE. */
long __fastcall squad_choose_vehicle_for_seat(
	long object_index, short palette_index, short mode, short *seat_index);

/* The low word of filter_range gives the first scenario filter and the high word the count.
   Only the first matching object definition decides. NONE allows every seat. */
bool __fastcall unit_seat_is_allowed(long filter_range, long object_index, long seat_index);

/* Return the number written, up to maximum_count. Test up to 64 seats including variant children. */
long __fastcall unit_collect_filtered_seats(
	long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results,
	long maximum_count);

/* Consume a pending swarm launch and write its velocity once. Otherwise return false. */
bool __fastcall creature_get_pending_launch_velocity(long object_index, point3f *velocity);

/* A swarm may turn the creature's parent into an actor. The stance and set are ignored. */
void __fastcall creature_on_animation_end(long object_index, long active_stance, long current_set);

#endif
