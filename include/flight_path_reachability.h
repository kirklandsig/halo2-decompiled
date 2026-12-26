/* Clear lines of flight to firing positions and to the waypoints linked to their areas. */

#ifndef FLIGHT_PATH_REACHABILITY_H
#define FLIGHT_PATH_REACHABILITY_H

#include "base_definitions.h"

union point3f;
struct s_flight_reachability_cache;
struct s_firing_position_source_record;
struct s_reference;

/* Tests the straight line between two points for obstacles other than the two given objects. A hit less
   than about 0.32 units before the target does not count (its squared distance is compared with 0.1). */
bool __fastcall path_is_flight_segment_clear(
	point3f const *origin, point3f const *target, long ignored_object_index,
	long second_ignored_object_index);

/* Returns whether a flight point in the cache is clear (1) or blocked (2), and tests the line to it if
   that is not known yet. The point counts as blocked when the level has no flight points. */
short __fastcall path_get_flight_point_access(
	short cached_index, point3f const *origin, s_flight_reachability_cache *reachability,
	long ignored_object_index);

/* Tests direct flight from origin (a point3f). For a blocked scenario position with a reachability
   cache, reaching any linked flight point suffices. The remaining leg is not tested. */
bool __fastcall firing_position_has_flight_access(
	byte *origin, long ignored_object_index, s_firing_position_source_record *position_record,
	s_reference reference, long *reachability);

#endif
