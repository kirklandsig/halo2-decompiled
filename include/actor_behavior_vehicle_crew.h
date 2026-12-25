/* Behaviors of actors in vehicles: getting out on their own (triggers 0x5b and 0x5c), halting for a
   friendly player (0x5a), fetching an ally on foot (0x59) and driving in combat (0x51). */

#ifndef ACTOR_BEHAVIOR_VEHICLE_CREW_H
#define ACTOR_BEHAVIOR_VEHICLE_CREW_H

struct s_slot_handler_0;
struct s_slot_handler_2;

/* Priority 3 when nobody sits in a weapon seat of the actor's vehicle and at least one of them is free and
   not reserved, so that a gunner is worth fetching. */
short __stdcall actor_behavior_vehicle_collect_priority(long actor_index);

extern s_slot_handler_0 g_actor_behavior_vehicle_exit;
extern s_slot_handler_0 g_actor_behavior_vehicle_escape;
extern s_slot_handler_2 g_actor_behavior_vehicle_halt;
extern s_slot_handler_2 g_actor_behavior_vehicle_collect;
extern s_slot_handler_2 g_actor_behavior_vehicle_combat;

#endif
