/* The priority and the start of the retreat behavior (type 0x3a), in which an actor runs from its threat. */

#ifndef ACTOR_BEHAVIOR_RETREAT_START_H
#define ACTOR_BEHAVIOR_RETREAT_START_H

struct s_slot;

/* Gives priority 3 while the actor sees its threat and the threat is one that it can keep track of. */
short __stdcall actor_behavior_retreat_priority(long actor_index);

/* Preserves a preset threat actor and minimum retreat time. */
bool __stdcall actor_behavior_retreat_start(long actor_index, s_slot *slot);

#endif
