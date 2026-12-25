/* Evasive driving when an actor controls a vehicle. */

#ifndef ACTOR_DRIVER_EVASION_CONTROL_H
#define ACTOR_DRIVER_EVASION_CONTROL_H

struct s_slot;

/* Steers and aims away from the hazard using the actor's predicted position half a second ahead. */
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot);

#endif
