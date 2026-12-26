/* Actors can rush a target or leap at it to strike. Aggressive pursuit favors melee and suppresses the
   behaviors that steer away from hazards. The actor can still dive. */

#ifndef ACTOR_BEHAVIOR_MELEE_H
#define ACTOR_BEHAVIOR_MELEE_H

struct s_slot_handler_0;
struct s_slot_handler_2;

extern s_slot_handler_0 g_actor_behavior_aggression;
extern s_slot_handler_0 g_actor_behavior_lone_aggression;
extern s_slot_handler_0 g_actor_behavior_threat_aggression;
extern s_slot_handler_2 g_actor_behavior_melee;
extern s_slot_handler_2 g_actor_behavior_leap_melee;

#endif
