/* Behaviors that lead to a rally (the group of type 0x46): two triggers (0x48 and 0x49), the joint rally
   of a clump (0x47) and the retreat wait (0x3b). */

#ifndef ACTOR_BEHAVIOR_RALLY_H
#define ACTOR_BEHAVIOR_RALLY_H

struct s_slot_handler_0;
struct s_slot_handler_2x;
struct s_slot_handler_1;

extern s_slot_handler_0 g_actor_behavior_rally_range;
extern s_slot_handler_0 g_actor_behavior_rally_attention;
extern s_slot_handler_2x g_actor_behavior_joint_rally;
extern s_slot_handler_1 g_actor_behavior_retreat_wait;
extern s_slot_handler_0 g_actor_behavior_squad_area_trigger;
extern s_slot_handler_0 g_actor_behavior_crouch_trigger;
extern s_slot_handler_0 g_actor_behavior_infantry_grenade;
extern s_slot_handler_0 g_actor_behavior_vehicle_grenade;

#endif
