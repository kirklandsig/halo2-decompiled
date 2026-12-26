/* Finds detours for an actor's open-ground path steps. */

#ifndef AVOIDANCE_SEARCH_H
#define AVOIDANCE_SEARCH_H

struct s_path_search_state;
struct s_actor_point_entry;

/* Appends detours and unchanged links to steps_out, advancing step_count_out up to four steps in all.
   Pass in whether the route reaches its goal in complete. Truncation clears it but still returns true.
   A failed detour returns false. On the last input step, is_goal_blocked_out can report an overlapping
   obstacle even for an incomplete route. Forced avoidance can retry through destructible objects.
   If requesting the first blocker (NONE if absent), supply obstacle_action_out too. Only its low short
   receives the action. */
bool __stdcall avoidance_build_path_steps(
	long actor_index, s_path_search_state *state, short count, s_actor_point_entry const *steps, bool force_avoidance,
	short *step_count_out, s_actor_point_entry *steps_out, bool *complete, long *blocking_object_out,
	long *obstacle_action_out, bool *is_goal_blocked_out);

#endif
