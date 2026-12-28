/* An actor can start a retreat from a threat or continue fleeing a particular actor named by another
   behavior. */

#ifndef ACTOR_BEHAVIOR_RETREAT_START_H
#define ACTOR_BEHAVIOR_RETREAT_START_H

struct s_slot;

/* Returns 3 for a visible threat the actor can remember, otherwise zero. */
short __stdcall actor_behavior_retreat_priority(long actor_index);

/* Starts a retreat and returns true if the actor has a threat prop (an object or swarm known to the AI)
   or a saved threat actor. Otherwise returns false. The route follows the header in the slot
   (s_retreat_slot_state in actor_behavior.h). If only the saved actor is available, the caller must
   supply an initialized route, with is_initialized set. An initialized route keeps its threat and
   minimum retreat time.
   Even a failed start stops the actor from using search areas. */
bool __stdcall actor_behavior_retreat_start(long actor_index, s_slot *slot);

#endif
