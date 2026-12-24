#pragma once

#include "ai_actor.h"
#include "firing_position_ownership.h"

struct s_actor_firing_position_state
{
    short field_0;
    short field_2;
    short field_4;
    bool field_6;
    bool field_7;
    bool field_8;
    bool field_9;
    bool field_a;
    bool field_b;
    s_path_node_position field_c;
    vector3f field_1c;
    signed char field_28;
};

bool actor_choose_firing_position(long arg_0, s_actor_firing_position_state *arg_1);
void *actor_get_character_crouch_settings(long arg_0);
bool actor_lookup_engagement_limits(long arg_0, long *arg_1, long *arg_2);
