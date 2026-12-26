/* Actors searching together share the latest sighting and a time limit. Retreat triggers can name a threat,
   request a callout, prompt a rally or plan a grenade throw. */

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
