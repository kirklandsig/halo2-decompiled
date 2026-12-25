/* The melee attack of a flying actor on a vehicle or on a target that sits in one (0x7c): the actor flies
   to a point above the target and strikes when it is just over it. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_MELEE_H
#define ACTOR_BEHAVIOR_VEHICLE_MELEE_H

struct s_slot;
struct s_slot_handler_2;

/* Notes the time at which the melee ended, to space out the next one. The behavior g_actor_behavior_melee
   uses the same function. */
void __stdcall actor_behavior_melee_stop(long actor_index, s_slot *slot);

/* Clears the target when that prop is removed. The retreat (0x3a) uses the same function for removed
   actors. */
void __stdcall actor_behavior_release_reference(long actor_index, s_slot *slot, long index);

extern s_slot_handler_2 g_actor_behavior_vehicle_melee;

#endif
