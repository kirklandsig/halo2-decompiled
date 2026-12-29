/* A driver looking for a gunner stops near an ally and offers a seat. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_COLLECT_H
#define ACTOR_BEHAVIOR_VEHICLE_COLLECT_H

struct s_slot;

/* Decides whether to continue a pickup, end it or hand it over to vehicle entry.
   Once the driver is approaching and less than twice the vehicle's clearance radius from the ally,
   requests a halt, puts the driver's vehicle in next with seat_index set to NONE and returns
   _behavior_vehicle_enter. Returns NONE if the ally or pickup priority is gone, or if the approach
   has started without vehicle settings. Otherwise returns g_actor_behavior_result_continue. */
short __stdcall actor_behavior_vehicle_collect_evaluate(long actor_index, s_slot *slot, s_slot *next);

#endif
