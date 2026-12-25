/* A clear grenade trajectory gives actor_update_weapon_fire one second to request the throw. */

#ifndef ACTOR_GRENADE_PREPARATION_H
#define ACTOR_GRENADE_PREPARATION_H

struct s_path_node_position;

/* The throw starts at the actor's eye position. */
bool __stdcall actor_prepare_grenade_throw(
	s_path_node_position const *target_point, long actor_index, long prop_index, long target_vehicle,
	bool tracks_target);

#endif
