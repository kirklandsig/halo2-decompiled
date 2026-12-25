/* The swarm actor (0x72) can order an attack (0x73), hold distance (0x74) or scatter after losses (0x76). */

#ifndef SWARM_BEHAVIORS_H
#define SWARM_BEHAVIORS_H

struct s_slot_handler_2;
struct s_slot_handler_0;
struct s_slot_handler_1;

extern s_slot_handler_2 g_actor_behavior_swarm_scatter;
extern s_slot_handler_2 g_actor_behavior_swarm_attack;
extern s_slot_handler_2 g_actor_behavior_swarm_hold_distance;
extern s_slot_handler_0 g_actor_behavior_swarm_claim_body;
extern s_slot_handler_1 g_actor_behavior_swarm_root;

#endif
