#include "actor_firing_position_selection.h"
#include "props.h"

// @flags /O2 /arch:SSE /Gr

long character_general_settings_get(long arg_0);
bool actor_is_following_path(long arg_0);
real actor_get_remaining_path_length(long arg_0);
void actor_reset_movement_goal(long arg_0);
long actor_has_obstructed_fire(long arg_0);
void __stdcall prop_update_path_location(long arg_0);
short actor_rate_line_of_fire(long arg_0, long arg_1, point3f const *arg_2, long arg_3);

// Checks range and line of fire from the current or planned position and requests another when needed.
// @retail 0x1af810
bool __stdcall actor_behavior_ranged_attack_move(long arg_0, s_slot *arg_1)
{
    s_actor_view *local_0 = (s_actor_view *)(g_actors->data + (arg_0 & 0xffff) * sizeof(s_actor_view));
    s_actor_firing_position_state *local_1 = (s_actor_firing_position_state *)((byte *)arg_1 + 0xc);
    bool local_2 = true;
    if (local_0->can_update_path && !local_0->is_passenger)
    {
        s_prop_node_view *local_3 = (s_prop_node_view *)(g_prop_references->data + (local_0->prop_index & 0xffff) * sizeof(s_prop_node_view));
        bool local_4 = false;
        dword *local_5 = (dword *)actor_get_character_crouch_settings(arg_0);
        if (local_5 && ((*local_5 & 2) || local_0->is_flying && (*local_5 & 4) && local_0->goal_type != 4) &&
            (!actor_is_following_path(arg_0) || 1.0f > actor_get_remaining_path_length(arg_0)))
        {
            local_4 = true;
            if (!REFERENCE_EQUAL(local_0->claimed_firing_position, g_firing_position_none))
                actor_remember_firing_position(arg_0, local_0->claimed_firing_position, false);
        }
        if (local_1->needs_new_position)
            local_4 = true;
        else if (!local_4)
        {
            byte *local_6;
            if (local_0->is_flying && (local_6 = (byte *)character_general_settings_get(local_0->character_index)) &&
                !(*local_6 & 2) && !actor_is_following_path(arg_0))
                local_4 = true;
            else
            {
                real local_7;
                real local_8;
                if (actor_lookup_engagement_limits(arg_0, (long *)&local_8, (long *)&local_7))
                {
                    s_actor_object_observation *local_9 = prop_state_get_from_ref((s_prop_datum *)local_3);
                    real local_10 = 0.0f;
                    bool local_11 = false;
                    local_8 *= 0.66f;
                    if (actor_is_following_path(arg_0))
                    {
                        local_10 = path_point_world_distance((s_path_node_position const *)((byte *)local_0 + 0x4ec), &local_9->position);
                        local_11 = true;
                    }
                    if (local_3->distance > local_7)
                    {
                        if (!local_11 || !(local_7 > local_10) || !(local_10 > local_8))
                            local_4 = true;
                    }
                    else if (!local_1->is_inside_minimum_range && local_8 > local_3->distance)
                    {
                        if (local_11)
                        {
                            if (!(local_7 > local_10) || !(local_10 > local_8))
                                local_4 = true;
                        }
                        else
                        {
                            s_prop_tracking_view *local_12 = prop_view_get_from_node((s_prop_node *)local_3);
                            if (!local_12 || local_12->is_approaching)
                                local_4 = true;
                        }
                    }
                }
                if (!local_4)
                {
                    *(byte *)&local_4 = (byte)actor_has_obstructed_fire(arg_0);
                    if (!local_4)
                    {
                        actor_update_path_location(arg_0);
                        prop_update_path_location(local_0->prop_index);
                        s_actor_object_observation *local_13 = prop_state_get_from_ref((s_prop_datum *)local_3);
                        local_4 = *(short *)((byte *)local_0 + 0x288) != local_13->output_index;
                    }
                }
            }
        }
        if (!local_0->has_reached_firing_position && local_3->visibility < 2)
            actor_reset_movement_goal(arg_0);
        if (local_4)
        {
            local_2 = actor_choose_firing_position(arg_0, local_1);
        }
        else if (actor_is_following_path(arg_0))
        {
            point3f local_14;
            path_point_get_world_position((s_path_node_position const *)((byte *)local_0 + 0x4ec), &local_14);
            if ((short)actor_rate_line_of_fire(arg_0, local_0->prop_index, &local_14, 1) > 0)
                local_1->needs_new_position = true;
        }
        else if (!actor_is_following_path(arg_0) && local_3->state >= 1 && local_3->state <= 2 &&
            !local_0->is_flying && !local_0->is_moving)
        {
            byte *local_16 = (byte *)actor_get_current_weapon_settings(arg_0);
            long local_15 = 0;
            if (local_16 && (*local_16 & 2))
                local_15 = 2;
            local_1->is_fire_line_blocked = (short)actor_rate_line_of_fire(arg_0, local_0->prop_index, &local_0->position, local_15) > 0;
        }
    }
    return local_2;
}
