#ifndef ACTOR_FIRING_POSITION_SELECTION_H
#define ACTOR_FIRING_POSITION_SELECTION_H

#include "ai_actor.h"
#include "firing_position_ownership.h"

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

bool actor_choose_firing_position(long arg_0, s_actor_firing_position_state *arg_1);
void *actor_get_character_crouch_settings(long arg_0);
bool actor_lookup_engagement_limits(long arg_0, long *arg_1, long *arg_2);

#endif
