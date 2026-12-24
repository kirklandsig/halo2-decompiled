// @flags /O2 /arch:SSE /Gr
/* When an actor in a ranged attack gives up its firing position for another one. */

#include "actor_firing_position_selection.h"
#include "props.h"

long character_general_settings_get(long character_index);
bool actor_is_following_path(long actor_index);
real actor_get_remaining_path_length(long actor_index);
void actor_reset_movement_goal(long actor_index);
long actor_has_obstructed_fire(long actor_index);
void __stdcall prop_update_path_location(long prop_index);
short actor_rate_line_of_fire(long actor_index, long prop_index, point3f const *firing_position, long aim_mode);

// When path updates are allowed, a non-passenger can change firing positions to regain range or a
// clear shot. A blocked shot from the planned destination requests a new position on the next update.
// Returns false only when actor_choose_firing_position reports failure.
// @retail 0x1af810
bool __stdcall actor_behavior_ranged_attack_move(long actor_index, s_slot *slot)
{
    s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
    s_actor_firing_position_state *attack_state = (s_actor_firing_position_state *)((byte *)slot + 0xc);
    bool result = true;
    if (actor->can_update_path && !actor->is_passenger)
    {
        s_prop_node_view *prop = (s_prop_node_view *)(g_prop_references->data + (actor->prop_index & 0xffff) * sizeof(s_prop_node_view));
        bool should_reposition = false;
        dword *crouch_settings = (dword *)actor_get_character_crouch_settings(actor_index);
        /* With crouch flag 2, search again off a path or with less than one unit left. Flag 4
           does the same for flying actors unless the goal type is 4. */
        if (crouch_settings && ((*crouch_settings & 2) || actor->is_flying && (*crouch_settings & 4) && actor->goal_type != 4) &&
            (!actor_is_following_path(actor_index) || 1.0f > actor_get_remaining_path_length(actor_index)))
        {
            should_reposition = true;
            if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
                actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
        }
        if (attack_state->needs_new_position)
            should_reposition = true;
        else if (!should_reposition)
        {
            byte *general_settings;
            if (actor->is_flying && (general_settings = (byte *)character_general_settings_get(actor->character_index)) &&
                !(*general_settings & 2) && !actor_is_following_path(actor_index))
                should_reposition = true;
            else
            {
                real maximum_range;
                real minimum_range;
                if (actor_lookup_engagement_limits(actor_index, (long *)&minimum_range, (long *)&maximum_range))
                {
                    s_actor_object_observation *target_state = prop_state_get_from_ref((s_prop_datum *)prop);
                    real destination_distance = 0.0f;
                    bool has_destination = false;
                    /* Allow the actor to close to 66 percent of minimum range. A destination strictly
                       between this limit and maximum range can already correct a range problem. */
                    minimum_range *= 0.66f;
                    if (actor_is_following_path(actor_index))
                    {
                        destination_distance = path_point_world_distance((s_path_node_position const *)((byte *)actor + 0x4ec), &target_state->position);
                        has_destination = true;
                    }
                    if (prop->distance > maximum_range)
                    {
                        if (!has_destination || !(maximum_range > destination_distance) || !(destination_distance > minimum_range))
                            should_reposition = true;
                    }
                    else if (!attack_state->is_inside_minimum_range && minimum_range > prop->distance)
                    {
                        if (has_destination)
                        {
                            if (!(maximum_range > destination_distance) || !(destination_distance > minimum_range))
                                should_reposition = true;
                        }
                        else
                        {
                            /* Without a path, retreat if the target approaches or tracking is missing. */
                            s_prop_tracking_view *target_view = prop_view_get_from_node((s_prop_node *)prop);
                            if (!target_view || target_view->is_approaching)
                                should_reposition = true;
                        }
                    }
                }
                if (!should_reposition)
                {
                    *(byte *)&should_reposition = (byte)actor_has_obstructed_fire(actor_index);
                    if (!should_reposition)
                    {
                        actor_update_path_location(actor_index);
                        prop_update_path_location(actor->prop_index);
                        s_actor_object_observation *updated_state = prop_state_get_from_ref((s_prop_datum *)prop);
                        /* Different path node bindings trigger a search even if only one point moves with
                           an object. */
                        should_reposition = *(short *)((byte *)actor + 0x288) != updated_state->output_index;
                    }
                }
            }
        }
        /* Low visibility can clear the movement goal even when no new search is due. */
        if (!actor->has_reached_firing_position && prop->visibility < 2)
            actor_reset_movement_goal(actor_index);
        if (should_reposition)
        {
            result = actor_choose_firing_position(actor_index, attack_state);
        }
        else if (actor_is_following_path(actor_index))
        {
            point3f destination;
            path_point_get_world_position((s_path_node_position const *)((byte *)actor + 0x4ec), &destination);
            if ((short)actor_rate_line_of_fire(actor_index, actor->prop_index, &destination, 1) > 0)
                attack_state->needs_new_position = true;
        }
        else if (!actor_is_following_path(actor_index) && prop->state >= 1 && prop->state <= 2 &&
            !actor->is_flying && !actor->is_moving)
        {
            byte *weapon_settings = (byte *)actor_get_current_weapon_settings(actor_index);
            long aim_mode = 0;
            if (weapon_settings && (*weapon_settings & 2))
                aim_mode = 2;
            attack_state->is_fire_line_blocked = (short)actor_rate_line_of_fire(actor_index, actor->prop_index, &actor->position, aim_mode) > 0;
        }
    }
    return result;
}
