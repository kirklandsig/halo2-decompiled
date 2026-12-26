/* An actor moves between firing positions in its squad areas and remembers the ones it reaches. */

#ifndef ACTOR_BEHAVIOR_SQUAD_AREA_H
#define ACTOR_BEHAVIOR_SQUAD_AREA_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_squad_area;

/* Returns 1 if the squad has an area matching the actor's travel on foot or by vehicle, otherwise zero.
   When searching an order's area list, considers only default and preferred areas. */
short __stdcall actor_behavior_squad_area_priority(long actor_index);

#endif
