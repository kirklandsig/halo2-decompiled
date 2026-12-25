/* Holding a firing position (behavior 5), and the standby group for actors that are not alert (0x6a) with
   a trigger of its own that never fires (0x6e). */

#ifndef ACTOR_BEHAVIOR_HOLD_POSITION_H
#define ACTOR_BEHAVIOR_HOLD_POSITION_H

struct s_slot_handler_2;
struct s_slot_handler_0;
struct s_slot_handler_1;

extern s_slot_handler_2 g_actor_behavior_hold_position;
extern s_slot_handler_0 g_actor_behavior_never_trigger;
extern s_slot_handler_1 g_actor_behavior_standby;

#endif
