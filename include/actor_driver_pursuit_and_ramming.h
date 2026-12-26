/* A driver follows the target while charging. When the gap closes, a ground driver can commit to a
   fixed heading to ram it. If the ram is ruled out, the driver seeks another firing position. */

#ifndef ACTOR_DRIVER_PURSUIT_AND_RAMMING_H
#define ACTOR_DRIVER_PURSUIT_AND_RAMMING_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_vehicle_ram;
extern s_slot_action_handler g_actor_behavior_vehicle_charging;

#endif
