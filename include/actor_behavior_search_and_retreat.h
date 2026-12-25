/* The joint search group (type 0x1b), in which actors that lost the same target search for it together,
   and the triggers that make an actor retreat (types 0x3c to 0x41, 0x43 and 0x44). */

#ifndef ACTOR_BEHAVIOR_SEARCH_AND_RETREAT_H
#define ACTOR_BEHAVIOR_SEARCH_AND_RETREAT_H

struct s_slot_handler_1x;
struct s_slot_handler_0;

extern s_slot_handler_1x g_actor_behavior_joint_search;
extern s_slot_handler_0 g_actor_behavior_retreat_overheat;
extern s_slot_handler_0 g_actor_behavior_retreat_surprise;
extern s_slot_handler_0 g_actor_behavior_retreat_outmatched;
extern s_slot_handler_0 g_actor_behavior_retreat_pressure;
extern s_slot_handler_0 g_actor_behavior_retreat_shield;
extern s_slot_handler_0 g_actor_behavior_retreat_proximity;
extern s_slot_handler_0 g_actor_behavior_retreat_leader;
extern s_slot_handler_0 g_actor_behavior_retreat_casualty;
extern s_slot_handler_0 g_actor_behavior_retreat_rally;
extern s_slot_handler_0 g_actor_behavior_retreat_grenade;

#endif
