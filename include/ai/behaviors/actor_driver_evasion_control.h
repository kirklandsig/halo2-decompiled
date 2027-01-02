/* Evasive driving when an actor controls a vehicle. */

#ifndef ACTOR_DRIVER_EVASION_CONTROL_H
#define ACTOR_DRIVER_EVASION_CONTROL_H

struct s_slot;

/* Steers a strafing vehicle away from a hazard using the driver's predicted position half a second ahead.
   At hazard speeds above 1.5 units per second, the driver steers sideways. The predicted
   offset, including height, picks the side. A failed ground trace reverses it.
   At 1.5 or less the driver steers from the hazard toward the predicted driver position.
   A zero direction gives world forward. Aims along the escape route and tries to boost
   when the facing dot product exceeds 0.8. Requests fire if the actor tracks the current
   target at threat level _threat_perceived or higher. Leaves slot alone. */
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot);

#endif
