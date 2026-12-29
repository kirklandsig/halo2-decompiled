/* Actors can rally together to return to the fight after a retreat. An actor can also rally
   when its target comes close, when the target pays it little attention or when the maximum
   wait after retreat expires.
   Other triggers send actors to squad areas, make them crouch or prompt grenade throws. */

#ifndef ACTOR_BEHAVIOR_RALLY_H
#define ACTOR_BEHAVIOR_RALLY_H

struct s_slot_trigger_handler;
struct s_slot_joint_action_handler;
struct s_slot_group_handler;

extern s_slot_trigger_handler g_actor_behavior_rally_range;
extern s_slot_trigger_handler g_actor_behavior_rally_attention;
extern s_slot_joint_action_handler g_actor_behavior_joint_rally;
extern s_slot_group_handler g_actor_behavior_retreat_wait;
extern s_slot_trigger_handler g_actor_behavior_squad_area_trigger;
extern s_slot_trigger_handler g_actor_behavior_crouch_trigger;
extern s_slot_trigger_handler g_actor_behavior_infantry_grenade;
extern s_slot_trigger_handler g_actor_behavior_vehicle_grenade;

extern s_slot_group_handler g_actor_behavior_rally_group;

#endif
