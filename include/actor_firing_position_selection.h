/* In a ranged attack the actor favors positions within weapon range and can peek from cover there. */

#ifndef ACTOR_FIRING_POSITION_SELECTION_H
#define ACTOR_FIRING_POSITION_SELECTION_H

#include "ai_actor.h"
#include "firing_position_ownership.h"

/* The ranged attack keeps its timers and cover goal in the behavior slot's local variables.
   After a failed search, combat prepares a separate s_hold_position_state in the next slot. */
struct s_actor_firing_position_state
{
	short position_change_ticks; /* Set to five seconds when the chosen position changes. */
	short dialogue_delay_ticks; /* Ticks until the next attempt to call out the target. */
	short movement_goal_reset_ticks; /* On expiry a grounded actor at its post drops the movement goal. */
	bool has_failed_search;
	bool needs_new_position;
	bool is_inside_minimum_range; /* Measured from the chosen firing position to the target. */
	bool suppresses_crouch;
	bool has_cover_goal;
	bool was_pose_requested; /* Set even when the unit refuses the peek. */
	s_path_node_position point; /* Cover point for the peek. The route leads to the animation start. */
	vector3f cover_facing; /* World direction. */
	signed char cover_pose_type; /* Side to peek from (e_cover_side), or zero if no pose was chosen. */
};
CHECK_OFFSET(s_actor_firing_position_state, point, 0xc);
CHECK_OFFSET(s_actor_firing_position_state, cover_pose_type, 0x28);

/* Tries to claim a position or set a cover goal. An empty search before first arrival sets has_failed_search
   and returns true. Only an empty search after arrival returns false and clears can_update_path.
   A usable cover pose with no route rules out the position but still returns true. */
bool actor_choose_firing_position(long actor_index, s_actor_firing_position_state *state);

/* Writes the current weapon's minimum and maximum distances as the bits of two reals, applying any style
   override. Returns false without touching either output if weapon settings are missing. */
bool actor_lookup_engagement_limits(long actor_index, long *minimum_range, long *maximum_range);

#endif
