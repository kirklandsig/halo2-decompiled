/* Finds detours for an actor's open-ground path steps. */

#ifndef AVOIDANCE_SEARCH_H
#define AVOIDANCE_SEARCH_H

struct s_path_search_state;
struct s_path_step_view;

/* Appends detours and unchanged links to steps_out, advancing step_count_out. Running out of room clears
   complete but still returns true. A failed detour returns false and can report a blocked final goal.
   Forced avoidance can retry through destructible objects. If requesting the first blocker (NONE if absent),
   supply obstacle_action_out too. Only its low short receives the action. */
bool __stdcall avoidance_build_path_steps(
	long actor_index, s_path_search_state *state, short count, s_path_step_view const *steps, bool force_avoidance,
	short *step_count_out, s_path_step_view *steps_out, bool *complete, long *blocking_object_out,
	long *obstacle_action_out, bool *is_goal_blocked_out);

#endif
