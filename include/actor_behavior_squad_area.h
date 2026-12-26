/* An actor moves between firing positions in its squad areas and remembers the ones it reaches. */

#ifndef ACTOR_BEHAVIOR_SQUAD_AREA_H
#define ACTOR_BEHAVIOR_SQUAD_AREA_H

struct s_slot_handler_2;

extern s_slot_handler_2 g_actor_behavior_squad_area;

/* Returns 1 if any squad area suits the actor on foot or in its vehicle, otherwise zero. */
short __stdcall actor_behavior_squad_area_priority(long actor_index);

#endif
