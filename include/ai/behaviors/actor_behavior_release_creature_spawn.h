/* A creature leaves its dying host and can join a nearby swarm. */

#ifndef ACTOR_BEHAVIOR_RELEASE_CREATURE_SPAWN_H
#define ACTOR_BEHAVIOR_RELEASE_CREATURE_SPAWN_H

struct s_slot;

/* Counts down the release timer on every call and returns k_actor_result_continue while time remains.
   At expiry tries to spawn the creature at the first revival marker, where a swarm creature can attach,
   or at the head. A parent can supply the marker. Then marks the host or swarm to die and
   returns NONE even if spawning failed. Ignores the third parameter. */
short __stdcall actor_behavior_release_creature_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);

#endif
