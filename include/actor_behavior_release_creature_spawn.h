/* The step of the release creature behavior (type 0x77) that creates the creature. */

#ifndef ACTOR_BEHAVIOR_RELEASE_CREATURE_SPAWN_H
#define ACTOR_BEHAVIOR_RELEASE_CREATURE_SPAWN_H

struct s_slot;

/* When the delay ends, tries to spawn the creature named by the unit's tag at the marker or, if missing,
   at the actor's head. */
short __stdcall actor_behavior_release_creature_evaluate(long actor_index, s_slot *slot, bool active);

#endif
