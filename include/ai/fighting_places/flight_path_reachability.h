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

/* Tells whether the straight path from origin to a flight point, a waypoint in the air, is clear.
   Returns _flight_point_access_clear or _flight_point_access_blocked (firing_position_approaches.h).
   cached_index is the place of the point in flight_point_cache, which keeps the result.
   Tests the line only on the first request for this place, even if later calls change the origin or
   ignored object. A missing flight group table counts as blocked. */
short __fastcall path_get_flight_point_access(
	short cached_index, point3f const *origin, s_flight_point_list *flight_point_cache,
	long ignored_object_index);

/* Returns true if the actor can fly straight to the position given by position_record.
   Pass NULL for flight_point_cache to test only the direct path.
   If that path is blocked, a cache and a reference to a position in a scenario zone
   allow a second test. Any reachable cached point in a flight group (an ordered list of flight
   points) linked to that position's area suffices. The remaining leg is not tested. */
bool __fastcall firing_position_has_flight_access(
	point3f const *origin, long ignored_object_index, s_firing_position_source_record *position_record,
	s_reference reference, s_flight_point_list *flight_point_cache);

#endif
