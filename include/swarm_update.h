/* The update that an actor makes of its swarm, and what happens when a creature takes over the body that
   it rides. */

#ifndef SWARM_UPDATE_H
#define SWARM_UPDATE_H

/* Clears the loss count once more than two seconds have passed since the last loss. Three passes steer all
   creatures, add wander, then apply the resulting orientations. */
void __stdcall swarm_update(long actor_index);

/* Revives the dead biped (type 0) the creature rides and tries to give it an actor in the same squad. */
void __stdcall swarm_creature_convert_parent_unit(long object_index);

#endif
