/* A driver fetching an ally on foot (type 0x59) stops near the ally and starts the vehicle entry behavior
   for the driver's own vehicle. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_COLLECT_H
#define ACTOR_BEHAVIOR_VEHICLE_COLLECT_H

struct s_slot;

/* Ends the pickup if the ally is missing or a gunner is no longer needed. */
short __stdcall actor_behavior_vehicle_collect_evaluate(long actor_index, s_slot *slot, s_slot *next);

#endif
