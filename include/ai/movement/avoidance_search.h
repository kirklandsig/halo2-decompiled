/* Finds detours for an actor's open-ground path steps. */

#ifndef AVOIDANCE_SEARCH_H
#define AVOIDANCE_SEARCH_H

struct s_path_search_state;
struct s_actor_point_entry;

/* Builds a route in steps_out from the given path steps, with detours around obstacles. Returns false
   only if a detour search fails and no retry succeeds. Otherwise returns true.
   Copies link steps and open steps with an empty detour list unchanged.
   A link step is one whose type is not NONE, such as a jump or a climb.

   Appends after the first *step_count_out steps and advances the count, up to four steps in all.
   On entry, complete says whether the input reaches the goal. Truncation clears it but still returns true.

   force_avoidance lets an actor on foot consider smashing, vaulting, leaping and climbing even when calm.
   A forced retry can ignore destructible objects in the group that blocks the way.

   The optional blocking_object_out receives the first blocker or NONE. Supply obstacle_action_out with it.
   It receives the first applicable _obstacle_ action from actor_path_maneuvers.h. Set it to NONE first.
   It stays unchanged if there is no blocker or no action applies.

   The optional is_goal_blocked_out receives true only if the last input step fails and its endpoint lies
   inside an obstacle expanded by the clearance radius, even on an incomplete route. Otherwise it receives false. */
bool __stdcall avoidance_build_path_steps(
	long actor_index, s_path_search_state *state, short count, s_actor_point_entry const *steps, bool force_avoidance,
	short *step_count_out, s_actor_point_entry *steps_out, bool *complete, long *blocking_object_out,
	short *obstacle_action_out, bool *is_goal_blocked_out);

#endif
