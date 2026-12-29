/* Finds the point that an actor goes to when it wants to reach a seat or another place at a vehicle, so
   that the vehicle's body is not in the way. */

#ifndef VEHICLE_APPROACH_H
#define VEHICLE_APPROACH_H

union point3f;
struct s_path_node_position;

/* Writes the actor's next approach point and returns true for a vertical approach or when the ground
   probe finds a path sector. A sector is a piece of walkable ground used by the path search.
   On the ground, probes below the target or a sideways detour and writes sector_index only if it
   finds a sector. Even if no sector is found, approach_point receives the hit or, on a miss,
   the chosen destination.
   approach_vertically selects the vertical approach. Boarding uses it when vertical boarding is enabled
   and the actor is flying or has the movement flight flag.
   A vertical approach skips the probe and leaves sector_index untouched. It aims one unit above the
   target until within two horizontal units. is_detour marks either a sideways or an upward offset.
   Both sector_index and is_detour are optional. */
bool __stdcall vehicle_find_approach_point(
	long actor_index, long object_index, point3f const *target_point, s_path_node_position *approach_point,
	long *sector_index, bool approach_vertically, bool *is_detour);

#endif
