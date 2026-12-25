/* Finds the point that an actor goes to when it wants to reach a seat or another place at a vehicle, so
   that the vehicle's body is not in the way. */

#ifndef VEHICLE_APPROACH_H
#define VEHICLE_APPROACH_H

union point3f;
struct s_path_node_position;

/* Finds a way around the vehicle and returns false if the ground probe finds no path sector. */
bool __stdcall vehicle_find_approach_point(
	long actor_index, long object_index, point3f const *target_point, s_path_node_position *approach_point,
	long *sector_index, bool uses_point_directly, bool *is_detour);

#endif
