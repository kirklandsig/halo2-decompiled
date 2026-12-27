/* The combat group chooses how to fight. In a ranged attack the actor seeks a firing position with a clear
   shot. */

#ifndef ACTOR_BEHAVIOR_COMBAT_H
#define ACTOR_BEHAVIOR_COMBAT_H

union point3f;
struct s_slot_group_handler;
struct s_slot_action_handler;

extern s_slot_group_handler g_actor_behavior_combat;
extern s_slot_action_handler g_actor_behavior_ranged_attack;

/* Tests the line of fire to the prop's last observed sight point. A prop represents an object or swarm
   known to the actor's group. Mode 0 starts 0.05 units above firing_position.
   For a living biped on foot, modes 1 and 2 predict standing and crouching eye height respectively.
   Do not use mode 3 for a living biped on foot. It reads the forward vector and offsets that
   this function passes as null.
   Returns 0 for clear, 2 for a hit within the first unit of a line at least one unit long, otherwise 4. */
short __fastcall actor_rate_line_of_fire(
	long actor_index, long prop_ref_index, point3f const *firing_position, long aim_mode);

#endif
