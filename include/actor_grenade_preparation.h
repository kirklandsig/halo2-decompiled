/* A clear grenade trajectory starts a one-second countdown to request the throw.
   Each successful recheck renews it. */

#ifndef ACTOR_GRENADE_PREPARATION_H
#define ACTOR_GRENADE_PREPARATION_H

struct s_path_node_position;

/* Test the first 90 percent of flight time on a low arc from the head. Ignore target_vehicle_index,
   or all vehicles if the thrower is riding. On success save the throw and return true. With tracks_target
   the actor can aim again at the prop before release. Failure leaves the plan unchanged. */
bool __stdcall actor_prepare_grenade_throw(
	s_path_node_position const *target_point, long actor_index, long prop_ref_index, long target_vehicle_index,
	bool tracks_target);

#endif
