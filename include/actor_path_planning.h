/* Actors plan routes on the ground or through the air and track arrival or failure.
   Steering also converts movement into a direction relative to the actor's facing. */

#ifndef ACTOR_PATH_PLANNING_H
#define ACTOR_PATH_PLANNING_H

#include "base_definitions.h"

union vector3f;

/* Check the path's validity flag. Arrival sets it. The path following update
   clears it if the actor is no longer following the path, even when that
   same update records the arrival. */
byte __fastcall actor_has_valid_route(long actor_index);

/* Check the recorded arrival even if the actor has since discarded the path. */
bool __fastcall actor_has_arrived(long actor_index);

/* Checks whether the last attempt to reach the movement goal failed. */
bool __fastcall actor_has_failed_to_arrive(long actor_index);

/* Returns the length of the path that is left, from the actor through the remaining points, or 0 when the
   actor is not on its way. */
real __fastcall actor_get_remaining_path_length(long actor_index);

/* Express the movement direction as forward, left and up components and normalize the result.
   With full_frame true, use forward and world up to find the left and up axes.
   With full_frame false, use only horizontal movement and set the up component to zero. */
void __stdcall actor_get_local_movement_direction(
	bool full_frame, vector3f const *vector, vector3f const *forward, vector3f *direction_out);

/* Plan a route to the actor's movement goal and return true for a usable route
   or when no move is needed. Passengers drop the goal and return false.
   Pass zero for a fresh search or the address of an s_path_search_state for this actor.
   A supplied sector search must already have run. The planner sets the destination
   and builds the route from the results. For flight, the planner reuses only the
   supplied search's flight point cache. A fresh flight search can collect its own points.
   A direct perch approach needs no search. */
bool __stdcall actor_plan_path(long actor_index, long existing_search);

#endif
