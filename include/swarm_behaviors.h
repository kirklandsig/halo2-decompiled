/* A swarm actor chooses when to attack, hold back, scatter or send a creature to revive a dead ally. */

#ifndef SWARM_BEHAVIORS_H
#define SWARM_BEHAVIORS_H

struct s_slot_handler_2;
struct s_slot_handler_0;
struct s_slot_handler_1;

/* After enough losses, scatter until all creatures clear three quarters of the scatter range, then start the timer. */
extern s_slot_handler_2 g_actor_behavior_swarm_scatter;

/* Run at the target and leap while the actor has a target. */
extern s_slot_handler_2 g_actor_behavior_swarm_attack;

/* Hold back while an ally fights close to the same target. */
extern s_slot_handler_2 g_actor_behavior_swarm_hold_distance;

/* Assign the nearest free creature to an unclaimed body with an upward revival marker. */
extern s_slot_handler_0 g_actor_behavior_swarm_claim_body;

/* Choose among the child behaviors in priority order. */
extern s_slot_handler_1 g_actor_behavior_swarm_root;

#endif
