/* A clear grenade trajectory gives actor_update_weapon_fire one second to request the throw. */

#ifndef ACTOR_GRENADE_PREPARATION_H
#define ACTOR_GRENADE_PREPARATION_H

struct s_path_node_position;

/* Test a low arc from the head, allowing for target_vehicle_index. On success save the throw
   and give it one second to start. With tracks_target the actor can aim again at the prop before
   release. Missing grenade settings or a blocked or impossible throw leave the plan unchanged. */
bool __stdcall actor_prepare_grenade_throw(
	s_path_node_position const *target_point, long actor_index, long prop_ref_index, long target_vehicle_index,
	bool tracks_target);

#endif
