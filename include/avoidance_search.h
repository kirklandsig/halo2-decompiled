/* Finds detours for an actor's open-ground path steps. */

#ifndef AVOIDANCE_SEARCH_H
#define AVOIDANCE_SEARCH_H

struct s_path_search_state;
struct s_path_step_view;

/* Replaces open-ground steps with detours and copies link steps unchanged. */
bool __stdcall avoidance_build_path_steps(
	long actor_index, s_path_search_state *state, short count, s_path_step_view const *steps, bool avoid,
	short *out_count, s_path_step_view *out, bool *complete, long *object_index, long *obstacle_action_out, bool *is_goal_blocked_out);

#endif
