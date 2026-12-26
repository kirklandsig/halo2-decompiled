/* A clear grenade trajectory gives the actor one second to request the throw.
   Each successful recheck renews that time. An accepted request clears the timer. */

#ifndef ACTOR_GRENADE_PREPARATION_H
#define ACTOR_GRENADE_PREPARATION_H

struct s_path_node_position;

/* Find a clear low arc from the actor's head. Test the first 90 percent of flight time.
   Obstacle traces ignore target_vehicle_index, or all vehicles if the thrower is riding.
   A separate test checks each segment for friendly bipeds.
   On success save the throw and return true. With tracks_target the actor can aim again
   at the tracked object before release. Failure leaves the plan unchanged. */
bool __stdcall actor_prepare_grenade_throw(
	s_path_node_position const *target_point, long actor_index, long prop_ref_index, long target_vehicle_index,
	bool tracks_target);

#endif
