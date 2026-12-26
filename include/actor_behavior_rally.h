/* Retreating actors can rally together. An actor can also rally when its target comes close,
   when the target pays it little attention or when its wait ends.
   Other triggers send actors to squad areas, make them crouch or prompt grenade throws. */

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

extern s_slot_handler_1 g_actor_behavior_rally_group;

#endif
