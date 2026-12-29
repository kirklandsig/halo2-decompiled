/* Actors can rush a target or leap at it to strike. Aggressive pursuit favors melee and suppresses the
   behaviors that steer away from hazards. The actor can still dive. */

#ifndef ACTOR_BEHAVIOR_MELEE_H
#define ACTOR_BEHAVIOR_MELEE_H

struct s_slot_trigger_handler;
struct s_slot_action_handler;

extern s_slot_trigger_handler g_actor_behavior_aggression;
extern s_slot_trigger_handler g_actor_behavior_lone_aggression;
extern s_slot_trigger_handler g_actor_behavior_threat_aggression;
extern s_slot_action_handler g_actor_behavior_melee;
extern s_slot_action_handler g_actor_behavior_leap_melee;

#endif
