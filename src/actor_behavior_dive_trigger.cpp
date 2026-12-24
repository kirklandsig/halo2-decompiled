// @flags /O2 /arch:SSE /Gr
/* The trigger that makes an actor on foot dive out of the way of a hazard: a dangerous unit, a projectile, a
   moving vehicle or a driverless vehicle with pending damage. */

#include "base_definitions.h"
#include "ai_actor.h"
#include "actor_shared_records.h"

bool actor_has_uninterruptible_animation(long actor_index);
real point_to_segment_distance_squared(point3f const *point, point3f const *segment_start, vector3f const *segment_vector);
real ray_get_sphere_entry(point3f const *origin, vector3f const *direction, point3f const *center, real radius);
void actor_check_threat_path(long actor_index, real distance, bool *near_point, bool *near_actor, bool *near_segment);
bool __stdcall actor_choose_dive_side(long actor_index, short *side, real *distance, point2f *heading, bool *is_over_drop);
bool actor_try_dive_animation(long actor_index, point2f const *heading, short side, real distance, real vertical_distance);
void *actor_get_character_evasion_settings(long actor_index);

/* The part of the character's evasion settings used here: the chance to retreat after a dive. */
struct s_character_dive_settings
{
    byte field_0[0x10];
    real retreat_chance;
};

// Tries a dive on foot if the unattached hazard threatens the actor over the next 1.5 seconds and
// the hazard permits a dive. A successful request prompts a call (line 0x24) and may start retreat (0x38).
// @retail 0x1a8c30
short __stdcall actor_behavior_dive_trigger(long actor_index, s_slot *slot)
{
    // The volatile result and the overwritten first value of is_in_path match the original's code.
    volatile short result = g_actor_behavior_result_none;
    s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
    if (actor->hazard_type == 0 ||
        ((s_prop_node_view *)g_prop_references->data)[actor->hazard_prop_index & 0xffff].state < 1 || actor->is_hazard_attached)
        return (short)result;
    real reaction_range = actor->hazard_bounds_radius + 3.0f;
    if (actor->hazard_midpoint_distance_squared > reaction_range * reaction_range || actor_has_uninterruptible_animation(actor_index) || actor->unit_index == NONE)
        return (short)result;
    vector3f hazard_path;
    point3f *hazard_start = &actor->hazard_position;
    hazard_path.i = *(real *)((byte *)actor + 0x388) - hazard_start->x;
    hazard_path.j = *(real *)((byte *)actor + 0x38c) - hazard_start->y;
    hazard_path.k = *(real *)((byte *)actor + 0x390) - hazard_start->z;
    real danger_radius = actor->hazard_radius;
    real path_distance_squared = point_to_segment_distance_squared(&actor->position, hazard_start, &hazard_path);
    bool is_in_path = path_distance_squared < danger_radius * danger_radius;
    actor_check_threat_path(actor_index, 0.0f, NULL, &is_in_path, NULL);
    if (is_in_path)
    {
        // A moving vehicle (3) is urgent under one second from impact. Other hazards must already
        // reach the actor and have a known timer below one second for a unit (1), or below 0.66 seconds
        // for a projectile (2) or a driverless vehicle with pending damage (4).
        bool is_urgent = false;
        real seconds_to_impact = ray_get_sphere_entry(&actor->hazard_position, &hazard_path, &actor->position, actor->hazard_radius);
        if (seconds_to_impact < 3.402823466e38f)
            seconds_to_impact *= 1.5f;
        switch (actor->hazard_type)
        {
        case 2:
            if (seconds_to_impact <= 0.0f && *(short *)((byte *)actor + 0x3ac) != NONE &&
                0.66f > (real)*(short *)((byte *)actor + 0x3ac) * g_game_time_globals->rate)
                is_urgent = true;
            break;
        case 4:
            if (seconds_to_impact <= 0.0f && *(short *)((byte *)actor + 0x3ac) != NONE &&
                0.66f > (real)*(short *)((byte *)actor + 0x3ac) * g_game_time_globals->rate)
                is_urgent = true;
            break;
        case 1:
            if (seconds_to_impact <= 0.0f && *(short *)((byte *)actor + 0x3ac) != NONE &&
                1.0f > (real)*(short *)((byte *)actor + 0x3ac) * g_game_time_globals->rate)
                is_urgent = true;
            break;
        case 3:
            if (1.0f > seconds_to_impact)
                is_urgent = true;
            break;
        }
        long dive_side;
        real dive_distance;
        point2f dive_heading;
        bool is_over_drop;
        bool clears_path = actor_choose_dive_side(actor_index, (short *)&dive_side, &dive_distance, &dive_heading, &is_over_drop);
        if ((short)dive_side != NONE && *(bool *)((byte *)actor + 0x35c) && actor->vehicle_index == NONE)
        {
            // Without urgency, a unit must already be in reach and types 2 and 4 must be under 0.25
            // seconds from impact. The dive must clear the path or beat the other available side.
            // The drop test cannot help here because actor_choose_dive_side allows no drop.
            bool is_worthwhile = false;
            switch (actor->hazard_type)
            {
            case 2:
            case 4:
                is_worthwhile = (clears_path || is_over_drop) && 0.25f > seconds_to_impact;
                break;
            case 1:
                if ((clears_path || is_over_drop) && seconds_to_impact <= 0.0f)
                    is_worthwhile = true;
                break;
            case 3:
                break;
            default:
                goto local_done;
            }
            if ((is_worthwhile || is_urgent) && actor_try_dive_animation(actor_index, &dive_heading, (short)dive_side, dive_distance, 0.0f))
            {
                s_character_dive_settings *evasion_settings = (s_character_dive_settings *)actor_get_character_evasion_settings(actor_index);
                ai_dialogue_request_actor_line(0x24, actor_index, NULL, NONE, NONE);
                if (evasion_settings && evasion_settings->retreat_chance > 0.0f &&
                    evasion_settings->retreat_chance > random_draw_fraction(&g_random_seeds->deterministic_seed))
                    result = 0x38;
            }
        }
    }
local_done:
    return (short)result;
}
