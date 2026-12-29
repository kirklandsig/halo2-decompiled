/* Triggers that request a retreat, plan a grenade throw during retreat or request a rally.
   The rally trigger fires if retreat still has high priority but is disabled for this decision. */

#ifndef ACTOR_BEHAVIOR_RETREAT_TRIGGERS_H
#define ACTOR_BEHAVIOR_RETREAT_TRIGGERS_H

struct s_slot_trigger_handler;

extern s_slot_trigger_handler g_actor_behavior_retreat_overheat;
extern s_slot_trigger_handler g_actor_behavior_retreat_surprise;
extern s_slot_trigger_handler g_actor_behavior_retreat_outmatched;
extern s_slot_trigger_handler g_actor_behavior_retreat_pressure;
extern s_slot_trigger_handler g_actor_behavior_retreat_shield;
extern s_slot_trigger_handler g_actor_behavior_retreat_proximity;
extern s_slot_trigger_handler g_actor_behavior_retreat_leader;
extern s_slot_trigger_handler g_actor_behavior_retreat_casualty;
extern s_slot_trigger_handler g_actor_behavior_retreat_rally;
extern s_slot_trigger_handler g_actor_behavior_retreat_grenade;

#endif
