/* A creature leaves its dying host and can join a nearby swarm. */

#ifndef ACTOR_BEHAVIOR_RELEASE_CREATURE_SPAWN_H
#define ACTOR_BEHAVIOR_RELEASE_CREATURE_SPAWN_H

#include "slot_handler.h"

/* Each running behavior has a slot. The start callback sets the delay just after the common header,
   and the evaluator counts it down. */
struct s_release_creature_slot
{
	s_slot_header header;
	short release_ticks;
	byte unknown0e[k_slot_local_bytes - sizeof(short)];
};

CHECK_SIZE(s_release_creature_slot, sizeof(s_slot));
CHECK_OFFSET(s_release_creature_slot, release_ticks, offsetof(s_slot, local_variables));

/* Counts down the release timer on every call and returns k_actor_result_continue while time remains.
   At expiry tries to spawn the creature at the first revival marker, where a swarm creature can attach,
   or at the head. A parent can supply the marker. Then marks the host or swarm to die and
   returns NONE even if spawning failed. Ignores the third parameter. */
short __stdcall actor_behavior_release_creature_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte);

#endif
