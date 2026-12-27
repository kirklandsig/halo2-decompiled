/* A creature leaves its dying host and can join a nearby swarm. */

#ifndef ACTOR_BEHAVIOR_RELEASE_CREATURE_SPAWN_H
#define ACTOR_BEHAVIOR_RELEASE_CREATURE_SPAWN_H

struct s_slot;

/* Counts down the release timer on every call and returns k_actor_result_continue while time remains.
   At expiry tries to spawn at the release marker or the head, then marks the host or swarm to die and
   returns NONE even if spawning failed. Ignores the third parameter. */
short __stdcall actor_behavior_release_creature_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);

#endif
