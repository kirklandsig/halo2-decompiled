/* Finds the point that an actor goes to when it wants to reach a seat or another place at a vehicle, so
   that the vehicle's body is not in the way. */

#ifndef VEHICLE_APPROACH_H
#define VEHICLE_APPROACH_H

union point3f;
struct s_path_node_position;

/* On the ground, probes below the target or a sideways detour. Returns false if no path sector is found.
   A vertical approach always succeeds and leaves sector_index alone. It aims one unit above the target
   until within two horizontal units. Both sector_index and is_detour are optional. */
bool __stdcall vehicle_find_approach_point(
	long actor_index, long object_index, point3f const *target_point, s_path_node_position *approach_point,
	long *sector_index, bool can_approach_vertically, bool *is_detour);

#endif
