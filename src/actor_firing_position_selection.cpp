// @flags /O2 /arch:SSE /Gr
/* How an actor in a ranged attack chooses its firing position: the search, the pose at a position with
   cover, and the check whether the target can be reached from there. */

#include "base_definitions.h"
#include "ai_actor.h"
#include "props.h"
#include "actor_shared_records.h"
#include "firing_position_ownership.h"
#include "actor_firing_position_selection.h"

struct s_actor_cover_pose;
struct s_actor_cover_marker;
void *actor_get_character_crouch_settings(long actor_index);
bool __stdcall actor_collect_object_cover_positions(long actor_index, point3f const *target_position, s_object_marker *markers, short *marker_indices);
bool actor_set_cover_pose_goal(s_actor_cover_pose const *candidate, long actor_index, s_reference reference, s_actor_cover_marker const *markers,
    bool alternate, s_path_node_position *pose_point_out, vector3f *facing_out, signed char *pose_type_out, bool *available_out);
/* The two outputs carry the bit patterns of real distances. */
bool actor_lookup_engagement_limits(long actor_index, long *minimum_range, long *maximum_range);
void prop_mark_unreachable(long prop_index, long actor_index, bool is_unreachable);

// Tries a cover pose when available, otherwise adopts the position directly. If a pose fits but has
// no path, the candidate is discarded. Only an empty search after the actor has reached a firing
// position returns false. An earlier miss sets has_failed_search for the behavior to act on.
// @retail 0x1af160
bool actor_choose_firing_position(long actor_index, s_actor_firing_position_state *state)
{
    s_actor_view *actor = actor_get(actor_index);
    s_prop_node_view *prop = prop_node_get(actor->prop_index);
    s_actor_object_observation *target_state = prop_state_get_from_ref((s_prop_datum *)prop);
    s_reference previous_position = actor->claimed_firing_position;
    dword *crouch_settings = (dword *)actor_get_character_crouch_settings(actor_index);
    /* The flags of the state are cleared through this local to match the original's code. */
    bool has_cover_markers = false;
    state->needs_new_position = has_cover_markers;
    state->has_cover_goal = has_cover_markers;
    state->was_pose_requested = has_cover_markers;
    state->cover_pose_type = has_cover_markers;
    state->is_inside_minimum_range = has_cover_markers;
    bool result = true;
    s_object_marker cover_markers[32];
    short marker_indices[32];
    if (!*(bool *)((byte *)actor + 0x3c) && actor->has_reached_firing_position)
        has_cover_markers = actor_collect_object_cover_positions(actor_index, &target_state->position, cover_markers, marker_indices);
    s_prop_search search;
    memset(&search, 0, sizeof(search));
    search.type = 0;
    *(short *)((byte *)&search + 0x69a) = 2;
    *(bool *)((byte *)&search + 0x698) = true;
    search.allows_both_area_types = crouch_settings && (*crouch_settings & 1);
    s_object_marker *usable_markers = has_cover_markers ? cover_markers : NULL;
    *(s_object_marker **)((byte *)&search + 0x64) = usable_markers;
    byte *scratch = ai_scratch_buffer_get();
    s_firing_position_candidate_view candidate;
    long previous_owner;
    bool path_found;
    s_reference chosen_position = firing_position_search_with_fallback(&search, actor_index, &candidate, &previous_owner, scratch, &path_found);
    if (REFERENCE_EQUAL(chosen_position, g_firing_position_none))
    {
        if (!actor->has_reached_firing_position)
        {
            state->position_change_ticks = 0;
            state->has_failed_search = true;
        }
        else
        {
            actor_get(actor_index)->can_update_path = false;
            result = false;
        }
    }
    else
    {
        bool is_cover_available = false;
        s_firing_position_definition_view *position_definition = firing_position_resolve_reference(chosen_position);
        bool has_pose_goal = false;
        if (*(short *)((byte *)&candidate + 0x5c) != 0 &&
            *(long *)((byte *)position_definition + 0x14) != NONE && *(long *)((byte *)position_definition + 0x14) != 0xffff)
        {
            has_pose_goal = actor_set_cover_pose_goal((s_actor_cover_pose const *)&candidate, actor_index, chosen_position, (s_actor_cover_marker const *)usable_markers,
                true, &state->point, &state->cover_facing, &state->cover_pose_type, &is_cover_available);
            if (has_pose_goal)
            {
                state->has_cover_goal = true;
                state->was_pose_requested = false;
            }
            else if (is_cover_available)
                chosen_position = g_firing_position_none;
        }
        if (!is_cover_available && !has_pose_goal)
            chosen_position = actor_adopt_firing_position(actor_index, chosen_position, previous_owner, scratch, path_found, true);
        if (!REFERENCE_EQUAL(chosen_position, previous_position))
        {
            /* Always 5 seconds: both ends of the range are the same. */
            long change_ticks = real_to_long(random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 5.0f, 5.0f) * g_game_time_globals->ticks_per_second);
            state->position_change_ticks = (short)change_ticks;
        }
        if (!REFERENCE_EQUAL(chosen_position, g_firing_position_none))
        {
            state->movement_delay_ticks = 0;
            actor->can_pass_through = true;
            real minimum_range;
            long maximum_range;
            /* Check minimum range from the position definition, even when a cover pose shifts the goal. */
            if (actor_lookup_engagement_limits(actor_index, (long *)&minimum_range, &maximum_range) &&
                minimum_range > path_point_world_distance((s_path_node_position const *)position_definition, &target_state->position))
                state->is_inside_minimum_range = true;
        }
        long weapon_index = actor_find_active_weapon(actor_index);
        if (weapon_index != NONE)
        {
            bool is_unreachable = true;
            byte *weapon_settings = (byte *)actor_get_character_weapon_settings(actor_index, ai_object_get(weapon_index)->definition_index);
            if (weapon_settings)
            {
                /* The target is reachable if the actor or a retained candidate is closer than the
                   weapon distance at offset 0xc. */
                if (*(real *)(weapon_settings + 0xc) > prop->distance)
                    is_unreachable = false;
                else if (!REFERENCE_EQUAL(chosen_position, g_firing_position_none))
                {
                    vector3f to_target;
                    vector3d_from_points3d(&candidate.point, &prop_state_get_from_ref((s_prop_datum *)prop)->position, &to_target);
                    if (length_sq3f(&to_target) < *(real *)(weapon_settings + 0xc) * *(real *)(weapon_settings + 0xc))
                        is_unreachable = false;
                }
                prop_mark_unreachable(actor->prop_index, actor_index, is_unreachable);
            }
        }
    }
    ai_scratch_buffer_release(scratch);
    return result;
}
