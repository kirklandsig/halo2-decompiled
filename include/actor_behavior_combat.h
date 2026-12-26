/* The combat group chooses how to fight. In a ranged attack the actor seeks a firing position with a clear
   shot. */

#ifndef ACTOR_BEHAVIOR_COMBAT_H
#define ACTOR_BEHAVIOR_COMBAT_H

union point3f;
struct s_slot_handler_1;
struct s_slot_handler_2;

extern s_slot_handler_1 g_actor_behavior_combat;
extern s_slot_handler_2 g_actor_behavior_ranged_attack;

/* Tests the line from the predicted aim origin at firing_position to the prop. The low aim mode starts 0.05
   units above ground. Returns 0 for clear, 2 for a hit within the first unit of a line at least one unit
   long, otherwise 4. */
short __fastcall actor_rate_line_of_fire(
	long actor_index, long prop_ref_index, point3f const *firing_position, long aim_mode);

#endif
