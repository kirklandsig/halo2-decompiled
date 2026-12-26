/* After combat, actors can visit the dead and regroup with allies. An actor that loses sight of a target can
   also inspect its last known position or try a grenade. */

#ifndef ACTOR_BEHAVIOR_POSTCOMBAT_H
#define ACTOR_BEHAVIOR_POSTCOMBAT_H

struct s_slot_handler_2;
struct s_slot_handler_1;
struct s_slot_handler_0;

extern s_slot_handler_2 g_actor_behavior_enemy_body;
extern s_slot_handler_2 g_actor_behavior_ally_body;
extern s_slot_handler_2 g_actor_behavior_regroup;
extern s_slot_handler_1 g_actor_behavior_postcombat;
extern s_slot_handler_1 g_actor_behavior_postcombat_allies;
extern s_slot_handler_0 g_actor_behavior_inspect_trigger;
extern s_slot_handler_0 g_actor_behavior_grenade_probe;

#endif
