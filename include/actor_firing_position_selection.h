/* How an actor in a ranged attack picks and keeps its firing position. actor_firing_position_update.cpp
   decides when it needs another one, actor_firing_position_selection.cpp chooses it. */
#ifndef ACTOR_FIRING_POSITION_SELECTION_H
#define ACTOR_FIRING_POSITION_SELECTION_H

#include "ai_actor.h"
#include "firing_position_ownership.h"

/* Ranged attack payload after the slot header. The first short overlays two bytes
   used separately when handing off to hold position. */
struct s_actor_firing_position_state
{
	short position_change_ticks;
	short dialogue_delay_ticks;
	short movement_delay_ticks;
	bool has_failed_search;
	bool needs_new_position;
	bool is_inside_minimum_range;
	bool suppresses_crouch;
	bool has_cover_goal;
	bool was_pose_requested;
	s_path_node_position point;
	vector3f cover_facing;
	signed char cover_pose_type;
};
CHECK_OFFSET(s_actor_firing_position_state, point, 0xc);
CHECK_OFFSET(s_actor_firing_position_state, cover_pose_type, 0x28);

bool actor_choose_firing_position(long actor_index, s_actor_firing_position_state *state);

// Both outputs carry the bit patterns of real distances.
bool actor_lookup_engagement_limits(long actor_index, long *minimum_range, long *maximum_range);
#endif
