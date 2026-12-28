/* Finds detours for an actor's open-ground path steps. */

#ifndef AVOIDANCE_SEARCH_H
#define AVOIDANCE_SEARCH_H

struct s_path_search_state;
struct s_actor_point_entry;

/* Builds a route in steps_out from the given path steps, with detours around obstacles, and returns true
   unless a detour search fails. Copies unobstructed steps and link steps unchanged. A link step is one whose
   type is not NONE, such as a jump or a climb. Appends after the first *step_count_out steps and advances
   the count, up to four steps in all. On entry, complete says whether the route reaches its goal. Truncation clears it but still returns true. If the last input step fails, is_goal_blocked_out
   can report an overlapping obstacle even for an incomplete route. Forced avoidance can retry through
   destructible objects. When blocking_object_out is supplied, it receives the first blocker or NONE.
   For that blocker obstacle_action_out receives the first action that can deal with it, such as smash,
   vault or jump. Without one it keeps its value, so the caller sets it to NONE first. */
bool __stdcall avoidance_build_path_steps(
	long actor_index, s_path_search_state *state, short count, s_actor_point_entry const *steps, bool force_avoidance,
	short *step_count_out, s_actor_point_entry *steps_out, bool *complete, long *blocking_object_out,
	short *obstacle_action_out, bool *is_goal_blocked_out);

#endif
