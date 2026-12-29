/* The behaviors of an actor that drives a swarm: when it attacks, holds back, scatters or sends a creature to
   revive a dead ally. Each of the handlers below is the entry of one behavior in the table of all behaviors.
   slot_handler.h explains their fields. */

#ifndef SWARM_BEHAVIORS_H
#define SWARM_BEHAVIORS_H

struct s_slot_action_handler;
struct s_slot_trigger_handler;
struct s_slot_group_handler;

/* Runs from the target and spreads out after enough losses. The time that this lasts begins once every creature
   is at least three quarters of the scatter distance from the target. */
extern s_slot_action_handler g_actor_behavior_swarm_scatter;

/* Runs at the target and leaps at it, for as long as the actor has a target. */
extern s_slot_action_handler g_actor_behavior_swarm_attack;

/* Holds back when a non-swarm ally in the actor's clump fights the same target from less than 4 world
   units away. A clump is a group of nearby actors of one team who share what they observe.
   The swarm goes on holding back while any such ally is less than 6 units from the target. */
extern s_slot_action_handler g_actor_behavior_swarm_hold_distance;

/* Sends a creature to take over the body of a dead ally. The body must be an unclaimed biped
   marked depleted that the actor perceives or has just lost track of. It must allow melee or firing.
   The trigger compares the first upward-facing revival marker on each eligible body and chooses
   the body whose selected marker is nearest the actor. This marker is where the creature can attach.
   It then chooses the creature nearest the body's origin among those
   with no parent and no body assignment. It acts only with AI active and at most 13 actors awake. */
extern s_slot_trigger_handler g_actor_behavior_swarm_claim_body;

/* Chooses whether the swarm actor follows a command script, scatters, holds its distance, attacks or holds
   position, in order of priority. The body claim trigger can give one creature an assignment without
   changing the actor's behavior. */
extern s_slot_group_handler g_actor_behavior_swarm_root;

#endif
