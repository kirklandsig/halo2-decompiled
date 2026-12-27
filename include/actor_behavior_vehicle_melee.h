/* The Sentinel approaches a vehicle or rider from above and strikes when the target comes within reach.
   This replaces its ordinary melee attack. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_MELEE_H
#define ACTOR_BEHAVIOR_VEHICLE_MELEE_H

struct s_slot;
struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_vehicle_melee;

/* Records the current tick for the cooldown shared with ordinary melee attacks. */
void __stdcall actor_behavior_melee_stop(long actor_index, s_slot *slot);

/* Clears the saved reference if it matches index. In vehicle melee, index is the removed prop reference
   (the actor's record of a known object or swarm). In retreat it is the removed threat actor's index. */
void __stdcall actor_behavior_release_reference(long actor_index, s_slot *slot, long index);

#endif
