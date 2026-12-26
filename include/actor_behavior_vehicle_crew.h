/* Drivers stop for friendly players, fetch gunners and seek firing positions. Riders can decide to leave or
   escape a vehicle. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_CREW_H
#define ACTOR_BEHAVIOR_VEHICLE_CREW_H

struct s_slot_handler_0;
struct s_slot_handler_2;

extern s_slot_handler_0 g_actor_behavior_vehicle_exit;
extern s_slot_handler_0 g_actor_behavior_vehicle_escape;
extern s_slot_handler_2 g_actor_behavior_vehicle_halt;
extern s_slot_handler_2 g_actor_behavior_vehicle_collect;
extern s_slot_handler_2 g_actor_behavior_vehicle_combat;

/* Returns 3 if the driver has a clump mate, no gunner and a free, unreserved weapon seat. Ignores boarding
   seats. Otherwise returns zero. */
short __stdcall actor_behavior_vehicle_collect_priority(long actor_index);

#endif
