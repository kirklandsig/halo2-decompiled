/* Evasive driving when an actor controls a vehicle. */

#ifndef ACTOR_DRIVER_EVASION_CONTROL_H
#define ACTOR_DRIVER_EVASION_CONTROL_H

struct s_slot;

/* Steers a strafing driver away from slow hazards and across the path of hazards moving faster than
   1.5 units per second, using the driver's predicted position half a second ahead. Aims along the
   escape route, requests boost once facing that way and requests fire if the current target is
   perceived. Leaves slot alone. */
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot);

#endif
