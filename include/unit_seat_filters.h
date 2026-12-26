/* Finds seats in vehicles: by kind when a squad is placed, and through the seat filters of the scenario
   for scripts. */

#ifndef UNIT_SEAT_FILTERS_H
#define UNIT_SEAT_FILTERS_H

struct s_object_seat;
union point3f;

/* Searches up to 64 seats on the unit and its variant children. */
short __fastcall squad_find_available_seat(
	long object_index, short mode, long *selected_object, short *occupied_count);

/* Searches the squad's vehicle chain for the requested definition and a free seat for mode. */
long __fastcall squad_choose_vehicle_for_seat(
	long object_index, short palette_index, short mode, short *seat_index);

// The low word of filter_range selects the first filter and the high word gives the count.
// NONE allows every seat.
bool __fastcall unit_seat_is_allowed(long filter_range, long object_index, long seat_index);

/* Returns the number of allowed seats copied from up to 64 seats on the unit and its variant children.
   seat_type 0 excludes steering seats, 1 requires weapon control, 2 excludes both and 3 requires
   steering. occupancy 1 requires a rider and 2 requires an empty seat. */
long __fastcall unit_collect_filtered_seats(
	long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results,
	long maximum_count);

// Report the swarm's pending launch velocity once. Other controllers return false.
bool __fastcall creature_get_pending_launch_velocity(long object_index, point3f *velocity);

/* Called when an animation that was asked of a creature has ended. */
void __fastcall creature_on_animation_end(long object_index, long active_stance, long current_set);

#endif
