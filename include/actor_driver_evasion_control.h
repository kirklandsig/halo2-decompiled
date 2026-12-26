/* Evasive driving when an actor controls a vehicle. */

#ifndef ACTOR_DRIVER_EVASION_CONTROL_H
#define ACTOR_DRIVER_EVASION_CONTROL_H

struct s_slot;

/* Predicts the driver's position half a second ahead, steers and aims along the escape route, and requests a
   boost once facing that way. */
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot);

#endif
