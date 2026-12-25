/* Two behaviors in which an actor shoots at an object instead of its target: at an obstacle on its path
   (type 9) and at an object that hides the target (type 0x1d). */

#ifndef ACTOR_BEHAVIOR_SHOOT_OBJECT_H
#define ACTOR_BEHAVIOR_SHOOT_OBJECT_H

struct s_slot_handler_2;

extern s_slot_handler_2 g_actor_behavior_shoot_obstacle;
extern s_slot_handler_2 g_actor_behavior_shoot_blocker;

#endif
