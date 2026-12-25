/* The squad area behavior (type 0x6b): the actor goes from one firing position to the next in the areas of
   its squad. */

#ifndef ACTOR_BEHAVIOR_SQUAD_AREA_H
#define ACTOR_BEHAVIOR_SQUAD_AREA_H

struct s_slot_handler_2;

/* Returns 1 when the actor's squad has an area to go to. */
short __stdcall actor_behavior_squad_area_priority(long actor_index);

extern s_slot_handler_2 g_actor_behavior_squad_area;

#endif
