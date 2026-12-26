/* A driver looking for a gunner stops near an ally and offers a seat. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_COLLECT_H
#define ACTOR_BEHAVIOR_VEHICLE_COLLECT_H

struct s_slot;

/* Continues the pickup until within two clearance radii, then fills next with a vehicle entry request for any
   seat and returns that behavior. Ends if the ally or need for a gunner is gone, or the approach lacks
   vehicle settings. */
short __stdcall actor_behavior_vehicle_collect_evaluate(long actor_index, s_slot *slot, s_slot *next);

#endif
