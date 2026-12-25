/* The taunt (behavior 0x79), which an actor performs once enough damage has added up since its last one,
   and the trigger that picks the weapon slot a unit uses against its target (0x7b). */

#ifndef ACTOR_BEHAVIOR_TAUNT_H
#define ACTOR_BEHAVIOR_TAUNT_H

struct s_slot_handler_2;
struct s_slot_handler_0;

extern s_slot_handler_2 g_actor_behavior_taunt;
extern s_slot_handler_0 g_actor_behavior_choose_weapon;

#endif
