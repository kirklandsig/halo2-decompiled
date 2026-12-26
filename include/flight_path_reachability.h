/* Clear lines of flight to firing positions and to the waypoints linked to their areas. */

#ifndef FLIGHT_PATH_REACHABILITY_H
#define FLIGHT_PATH_REACHABILITY_H

#include "base_definitions.h"

union point3f;
struct s_flight_point_list;
struct s_firing_position_source_record;
struct s_reference;

/* Returns true if the straight flight path is clear after ignoring the two given objects.
   A hit less than about 0.32 units before the target does not count. The squared distance
   is compared with 0.1. */
bool __fastcall path_is_flight_segment_clear(
	point3f const *origin, point3f const *target, long ignored_object_index,
	long second_ignored_object_index);

/* Returns 1 for clear or 2 for blocked. Tests the line only on the first request for this cache
   slot, even if later calls change the origin or ignored object. A missing flight group table
   counts as blocked. */
short __fastcall path_get_flight_point_access(
	short cached_index, point3f const *origin, s_flight_point_list *reachability,
	long ignored_object_index);

/* Returns true if the actor can fly straight to the firing position or reach a cached point
   in a flight group linked to the scenario position's area. The remaining leg is not tested.
   origin points to a point3f. Pass the flight point list in reachability, or NULL for the
   direct test alone. */
bool __fastcall firing_position_has_flight_access(
	byte *origin, long ignored_object_index, s_firing_position_source_record *position_record,
	s_reference reference, long *reachability);

#endif
