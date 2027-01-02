/* An actor on foot can dive away from projectiles and from moving or damaged vehicles. */

#ifndef ACTOR_BEHAVIOR_DIVE_TRIGGER_H
#define ACTOR_BEHAVIOR_DIVE_TRIGGER_H

struct s_slot;

/* Requests a dive if the hazard warrants one. The actor must have noticed it but can have lost sight
   of it. A hazard attached to the actor cannot prompt a dive. If the unit accepts the dive, the trigger
   requests a callout and may return the retreat group. Otherwise it returns NONE, even for a dive
   without retreat. */
short __stdcall actor_behavior_dive_trigger(long actor_index, s_slot *slot);

#endif
