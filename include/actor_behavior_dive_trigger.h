/* The trigger that makes an actor on foot dive out of the way of a hazard: a dangerous unit, a projectile,
   a moving vehicle or a driverless vehicle with pending damage. */

#ifndef ACTOR_BEHAVIOR_DIVE_TRIGGER_H
#define ACTOR_BEHAVIOR_DIVE_TRIGGER_H

struct s_slot;

/* Tries a dive on foot if the unattached hazard threatens the actor over the next 1.5 seconds and the
   hazard permits a dive. A successful request prompts a call (line 0x24) and may start retreat (0x38). */
short __stdcall actor_behavior_dive_trigger(long actor_index, s_slot *slot);

#endif
