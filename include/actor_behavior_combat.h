/* The combat behavior group (type 0xe), which picks among the ways to fight, and the ranged attack
   behavior (type 0xf), which takes up firing positions and shoots at a visible target. */

#ifndef ACTOR_BEHAVIOR_COMBAT_H
#define ACTOR_BEHAVIOR_COMBAT_H

union point3f;
struct s_slot_handler_1;
struct s_slot_handler_2;

/* Returns 0 for a clear line and 4 for a blocked one, except that a hit in the first unit of a line at
   least one unit long scores 2. */
short __fastcall actor_rate_line_of_fire(
	long actor_index, long prop_ref_index, point3f const *firing_position, long aim_mode);

extern s_slot_handler_1 g_actor_behavior_combat;
extern s_slot_handler_2 g_actor_behavior_ranged_attack;

#endif
