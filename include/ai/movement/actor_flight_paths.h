/* Flying actors try a straight flight first, then a detour through the flight points of a firing position's area.
   Flight points are places in the air, kept in ordered groups and linked to the area. */

#ifndef ACTOR_FLIGHT_PATHS_H
#define ACTOR_FLIGHT_PATHS_H

// The request starts at s_actor_view::goal_type and the result at has_valid_path.
struct s_actor_flight_request;
union point3f;
struct s_path_node_position;
struct s_reference;
struct s_flight_point_list;
struct s_flight_path_result;

/* Builds a direct flight route in route, or searches for a detour through the area's flight points,
   and returns true for a usable route. The result is still true when the remaining steps need another search.
   The route leads to requested_point, or to the animation start for a perch or landing that supplies one.
   A final perch approach can also set the facing in request.
   Both searches ignore the flying unit's root. The direct test also ignores the supplied target
   object, either the tracked object's root or an explicit target.
   Only fixed firing positions allow a detour. Pass NULL for flight_point_cache to collect the area's points here. */
bool __stdcall path_build_flight_route(
	s_actor_flight_request *request, long actor_index, point3f const *start_position,
	s_path_node_position const *requested_point, s_reference detour_firing_position,
	s_flight_point_list *flight_point_cache, long ignored_target_index, s_flight_path_result *route);

#endif
