/* Plans an actor's path to its movement goal, on the ground or through the air, and keeps track of how the
   move goes. */

#ifndef ACTOR_PATH_PLANNING_H
#define ACTOR_PATH_PLANNING_H

#include "base_definitions.h"

union vector3f;

/* Checks whether the actor has a path, including one just completed. */
byte __fastcall actor_has_valid_route(long actor_index);

bool __fastcall actor_has_arrived(long actor_index);

/* Checks whether the last attempt to reach the movement goal failed. */
bool __fastcall actor_has_failed_to_arrive(long actor_index);

/* Returns the length of the path that is left, from the actor through the remaining points, or 0 when the
   actor is not on its way. */
real __fastcall actor_get_remaining_path_length(long actor_index);

// Express the direction relative to forward. A planar frame discards the vertical component.
void __stdcall actor_get_local_movement_direction(
	bool full_frame, vector3f const *vector, vector3f const *forward, vector3f *out);

/* Passengers lose their goal and return false. */
bool __stdcall actor_plan_path(long actor_index, long existing_search);

#endif
