/* The immediate finish behavior (_behavior_immediate_finish) finishes as soon as it is evaluated and gives
   the actor no orders. A command script requests it while its follow order is active. */

#ifndef ACTOR_BEHAVIOR_IMMEDIATE_FINISH_H
#define ACTOR_BEHAVIOR_IMMEDIATE_FINISH_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_immediate_finish;

#endif
