/* Melee attacks of actors: the melee behavior (type 0x10), which runs up to the target and strikes it, the
   leap melee (0x11), which jumps at it, and three triggers that make an actor pursue its target
   aggressively (0x42, 0x18 and 0x19). */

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
