/* A swarm actor chooses when to attack, hold back, scatter or send a creature to revive a dead ally. */

#ifndef SWARM_BEHAVIORS_H
#define SWARM_BEHAVIORS_H

struct s_slot_action_handler;
struct s_slot_trigger_handler;
struct s_slot_group_handler;

/* After enough losses, scatter away from the target. Start the scatter timer once every creature
   is at least three quarters of the scatter distance from the target. */
extern s_slot_action_handler g_actor_behavior_swarm_scatter;

/* Run at the target and leap while the actor has a target. */
extern s_slot_action_handler g_actor_behavior_swarm_attack;

/* Holds back when a non-swarm ally in the clump fights the same target from less than 4 world units
   away. Continues to hold back while any such ally is less than 6 units away. */
extern s_slot_action_handler g_actor_behavior_swarm_hold_distance;

/* With AI active and at most 13 actors awake, choose the unclaimed ally body whose upward revival
   marker is nearest the actor. Send the free creature nearest the body's origin. */
extern s_slot_trigger_handler g_actor_behavior_swarm_claim_body;

/* Choose among the child behaviors in priority order. */
extern s_slot_group_handler g_actor_behavior_swarm_root;

#endif
