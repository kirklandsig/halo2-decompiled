/* An actor on foot can shoot an obstacle to clear its path. During a joint search it can also shoot an
   object blocking its view of the target. */

#ifndef ACTOR_BEHAVIOR_SHOOT_OBJECT_H
#define ACTOR_BEHAVIOR_SHOOT_OBJECT_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_shoot_obstacle;
extern s_slot_action_handler g_actor_behavior_shoot_blocker;

#endif
