/* Actors plan routes on the ground or through the air and track arrival or failure. */

#ifndef ACTOR_PATH_PLANNING_H
#define ACTOR_PATH_PLANNING_H

#include "base_definitions.h"

union vector3f;

/* Check the path's validity flag. Arrival sets it, but the next path following update clears it. */
byte __fastcall actor_has_valid_route(long actor_index);

/* Check the recorded arrival even if the actor has since discarded the path. */
bool __fastcall actor_has_arrived(long actor_index);

/* Checks whether the last attempt to reach the movement goal failed. */
bool __fastcall actor_has_failed_to_arrive(long actor_index);

/* Returns the length of the path that is left, from the actor through the remaining points, or 0 when the
   actor is not on its way. */
real __fastcall actor_get_remaining_path_length(long actor_index);

/* Project vector onto the axes of forward and normalize the result. With full_frame false,
   discard the vertical component. */
void __stdcall actor_get_local_movement_direction(
	bool full_frame, vector3f const *vector, vector3f const *forward, vector3f *direction_out);

/* Pass a search state address in existing_search, or zero to start a fresh search.
   Returns true for a usable route or when no move is needed. Passengers drop the goal and return false. */
bool __stdcall actor_plan_path(long actor_index, long existing_search);

#endif
