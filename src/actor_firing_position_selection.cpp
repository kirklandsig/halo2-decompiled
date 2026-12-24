#include "base_definitions.h"
#include "ai_actor.h"
#include "props.h"
#include "actor_shared_records.h"
#include "firing_position_ownership.h"

// @flags /O2 /arch:SSE /Gr

#include "actor_firing_position_selection.h"

struct s_actor_cover_pose;
struct s_actor_cover_marker;
void *actor_get_character_crouch_settings(long arg_0);
bool __stdcall actor_collect_object_cover_positions(long arg_0, point3f const *arg_1, s_object_marker *arg_2, short *arg_3);
bool actor_set_cover_pose_goal(s_actor_cover_pose const *arg_2, long arg_0, s_reference arg_1, s_actor_cover_marker const *arg_8,
    bool arg_3, s_path_node_position *arg_4, vector3f *arg_5, signed char *arg_6, bool *arg_7);
bool actor_lookup_engagement_limits(long arg_0, long *arg_1, long *arg_2);
void prop_mark_unreachable(long arg_0, long arg_1, bool arg_2);

// Finds a firing position, tries a pose at cover and checks the resulting range against the weapon limits.
// @retail 0x1af160
bool actor_choose_firing_position(long arg_0, s_actor_firing_position_state *arg_1)
{
    s_actor_view *local_0 = actor_get(arg_0);
    s_prop_node_view *local_1 = prop_node_get(local_0->prop_index);
    s_actor_object_observation *local_2 = prop_state_get_from_ref((s_prop_datum *)local_1);
    s_reference local_3 = local_0->claimed_firing_position;
    dword *local_4 = (dword *)actor_get_character_crouch_settings(arg_0);
    bool local_6 = false;
    arg_1->needs_new_position = local_6;
    arg_1->has_cover_goal = local_6;
    arg_1->was_pose_requested = local_6;
    arg_1->cover_pose_type = local_6;
    arg_1->is_inside_minimum_range = local_6;
    bool local_5 = true;
    s_object_marker local_7[32];
    short local_8[32];
    if (!*(bool *)((byte *)local_0 + 0x3c) && local_0->has_reached_firing_position)
        local_6 = actor_collect_object_cover_positions(arg_0, &local_2->position, local_7, local_8);
    s_prop_search local_9;
    memset(&local_9, 0, sizeof(local_9));
    local_9.type = 0;
    *(short *)((byte *)&local_9 + 0x69a) = 2;
    *(bool *)((byte *)&local_9 + 0x698) = true;
    local_9.allows_both_area_types = local_4 && (*local_4 & 1);
    s_object_marker *local_10 = local_6 ? local_7 : NULL;
    *(s_object_marker **)((byte *)&local_9 + 0x64) = local_10;
    byte *local_11 = ai_scratch_buffer_get();
    s_firing_position_candidate_view local_12;
    long local_13;
    bool local_14;
    s_reference local_15 = firing_position_search_with_fallback(&local_9, arg_0, &local_12, &local_13, local_11, &local_14);
    if (REFERENCE_EQUAL(local_15, g_firing_position_none))
    {
        if (!local_0->has_reached_firing_position)
        {
            arg_1->position_change_ticks = 0;
            arg_1->has_failed_search = true;
        }
        else
        {
            actor_get(arg_0)->can_update_path = false;
            local_5 = false;
        }
    }
    else
    {
        bool local_17 = false;
        s_firing_position_definition_view *local_16 = firing_position_resolve_reference(local_15);
        bool local_18 = false;
        if (*(short *)((byte *)&local_12 + 0x5c) != 0 &&
            *(long *)((byte *)local_16 + 0x14) != NONE && *(long *)((byte *)local_16 + 0x14) != 0xffff)
        {
            local_18 = actor_set_cover_pose_goal((s_actor_cover_pose const *)&local_12, arg_0, local_15, (s_actor_cover_marker const *)local_10,
                true, &arg_1->point, &arg_1->cover_facing, &arg_1->cover_pose_type, &local_17);
            if (local_18)
            {
                arg_1->has_cover_goal = true;
                arg_1->was_pose_requested = false;
            }
            else if (local_17)
                local_15 = g_firing_position_none;
        }
        if (!local_17 && !local_18)
            local_15 = actor_adopt_firing_position(arg_0, local_15, local_13, local_11, local_14, true);
        if (!REFERENCE_EQUAL(local_15, local_3))
        {
            long local_21 = real_to_long(random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 5.0f, 5.0f) * g_game_time_globals->ticks_per_second);
            arg_1->position_change_ticks = (short)local_21;
        }
        if (!REFERENCE_EQUAL(local_15, g_firing_position_none))
        {
            arg_1->movement_delay_ticks = 0;
            local_0->can_pass_through = true;
            real local_22;
            long local_25;
            if (actor_lookup_engagement_limits(arg_0, (long *)&local_22, &local_25) &&
                local_22 > path_point_world_distance((s_path_node_position const *)local_16, &local_2->position))
                arg_1->is_inside_minimum_range = true;
        }
        long local_23 = actor_find_active_weapon(arg_0);
        if (local_23 != NONE)
        {
            bool local_26 = true;
            byte *local_24 = (byte *)actor_get_character_weapon_settings(arg_0, ai_object_get(local_23)->definition_index);
            if (local_24)
            {
                if (*(real *)(local_24 + 0xc) > local_1->distance)
                    local_26 = false;
                else if (!REFERENCE_EQUAL(local_15, g_firing_position_none))
                {
                    vector3f local_29;
                    vector3d_from_points3d(&local_12.point, &prop_state_get_from_ref((s_prop_datum *)local_1)->position, &local_29);
                    if (length_sq3f(&local_29) < *(real *)(local_24 + 0xc) * *(real *)(local_24 + 0xc))
                        local_26 = false;
                }
                prop_mark_unreachable(local_0->prop_index, arg_0, local_26);
            }
        }
    }
    ai_scratch_buffer_release(local_11);
    return local_5;
}
