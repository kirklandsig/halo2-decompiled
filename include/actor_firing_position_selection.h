/* How an actor in a ranged attack picks and keeps its firing position. actor_firing_position_update.cpp
   decides when it needs another one, actor_firing_position_selection.cpp chooses it. */
#ifndef ACTOR_FIRING_POSITION_SELECTION_H
#define ACTOR_FIRING_POSITION_SELECTION_H

#include "ai_actor.h"
#include "firing_position_ownership.h"

/* The state of the ranged attack (behavior 0xf) in its slot, after the header. actor_behavior_combat.cpp
   reads the same bytes as s_slot_0f. */
struct s_actor_firing_position_state
{
    short position_change_ticks;
    short field_2;
    short movement_delay_ticks;
    bool has_failed_search;
    bool needs_new_position;
    bool is_inside_minimum_range;
    bool is_fire_line_blocked;
    bool has_cover_goal;
    bool was_pose_requested;
    s_path_node_position point;
    vector3f cover_facing;
    signed char cover_pose_type;
};

bool actor_choose_firing_position(long actor_index, s_actor_firing_position_state *state);
void *actor_get_character_crouch_settings(long actor_index);
/* Gives the two ranges of the current weapon; they are reals, passed as longs. */
bool actor_lookup_engagement_limits(long actor_index, long *minimum_range, long *maximum_range);
#endif