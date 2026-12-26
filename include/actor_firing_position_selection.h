/* In a ranged attack the actor chooses a firing position within weapon range and can take a cover pose there. */

#ifndef ACTOR_FIRING_POSITION_SELECTION_H
#define ACTOR_FIRING_POSITION_SELECTION_H

#include "ai_actor.h"
#include "firing_position_ownership.h"

/* The ranged attack keeps its timers and cover goal here. On a switch to hold position the
   next slot uses the first two bytes for the new position request and its settings. */
struct s_actor_firing_position_state
{
	short position_change_ticks;
	short dialogue_delay_ticks;
	short movement_delay_ticks; /* On expiry a grounded actor at its post drops the movement goal. */
	bool has_failed_search;
	bool needs_new_position;
	bool is_inside_minimum_range; /* Measured from the chosen firing position to the target. */
	bool suppresses_crouch;
	bool has_cover_goal;
	bool was_pose_requested;
	s_path_node_position point; /* Start of the cover pose. */
	vector3f cover_facing;
	signed char cover_pose_type; /* Zero if no pose was chosen. */
};
CHECK_OFFSET(s_actor_firing_position_state, point, 0xc);
CHECK_OFFSET(s_actor_firing_position_state, cover_pose_type, 0x28);

/* Tries to claim a position or set a cover goal. A failed search before first arrival sets has_failed_search
   for combat to handle. Only a failed search after arrival returns false and disables path updates. */
bool actor_choose_firing_position(long actor_index, s_actor_firing_position_state *state);

/* Writes the current weapon's minimum and maximum distances as the bits of two reals, applying any style
   override. Returns false without touching either output if weapon settings are missing. */
bool actor_lookup_engagement_limits(long actor_index, long *minimum_range, long *maximum_range);

#endif
