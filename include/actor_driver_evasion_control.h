/* Evasive driving when an actor controls a vehicle. */

#ifndef ACTOR_DRIVER_EVASION_CONTROL_H
#define ACTOR_DRIVER_EVASION_CONTROL_H

struct s_slot;

/* Steers a strafing vehicle away from a hazard using the driver's predicted position half a second ahead.
   At hazard speeds above 1.5 units per second, the driver steers sideways toward the predicted
   side of the hazard's path. A failed sector trace reverses that choice. At lower speeds or exactly
   1.5 units per second, the driver steers directly away from the hazard.
   Aims along the escape route and requests boost once facing that way. Requests fire if the actor
   tracks the current target at threat level _threat_perceived or higher. Leaves slot alone. */
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot);

#endif
