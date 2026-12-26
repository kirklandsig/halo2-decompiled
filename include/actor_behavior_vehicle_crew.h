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

/* Returns high priority (3) for a gunner pickup if the driver's clump has another member,
   no weapon seat is occupied and at least one weapon seat is free and unreserved.
   Otherwise returns zero. Boarding seats never count. A clump is a group of nearby teammates.
   The pickup start checks whether another member is on foot. */
short __stdcall actor_behavior_vehicle_collect_priority(long actor_index);

#endif
