/* An actor on foot can dive away from a dangerous unit, a projectile or a vehicle about to hit or explode. */

#ifndef ACTOR_BEHAVIOR_DIVE_TRIGGER_H
#define ACTOR_BEHAVIOR_DIVE_TRIGGER_H

struct s_slot;

/* Checks a perceived, unattached hazard for imminent danger. A successful dive prompts a callout and may
   return the retreat group. All other outcomes return NONE, including a dive without retreat. */
short __stdcall actor_behavior_dive_trigger(long actor_index, s_slot *slot);

#endif
