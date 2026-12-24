#include "base_definitions.h"
#include "ai_actor.h"
#include "actor_shared_records.h"

// @flags /O2 /arch:SSE /Gr

bool actor_has_uninterruptible_animation(long arg_0);
real point_to_segment_distance_squared(point3f const *arg_0, point3f const *arg_1, vector3f const *arg_2);
real ray_get_sphere_entry(point3f const *arg_0, vector3f const *arg_1, point3f const *arg_2, real arg_3);
void actor_check_threat_path(long arg_0, real arg_1, bool *arg_2, bool *arg_3, bool *arg_4);
bool __stdcall actor_choose_dive_side(long arg_0, short *arg_1, real *arg_2, point2f *arg_3, bool *arg_4);
bool actor_try_dive_animation(long arg_0, point2f const *arg_1, short arg_2, real arg_3, real arg_4);
void *actor_get_character_evasion_settings(long arg_0);

struct s_character_dive_settings
{
    byte field_0[0x10];
    real retreat_chance;
};

// The radius square happens after the call to point_to_segment_distance_squared, the flag is set
// before it and the second switch assigns the flag from the condition, as in
// retail. Register arguments are set up right to left in declared order, so
// retail's setup means ray_get_sphere_entry takes (origin, direction, center, radius) and
// actor_try_dive_animation (actor index, point, ...); with both orders this function matches.
// @retail 0x1a8c30
short __stdcall actor_behavior_dive_trigger(long arg_0, s_slot *arg_1)
{
    volatile short local_1 = g_actor_behavior_result_none;
    s_actor_view *local_0 = (s_actor_view *)(g_actors->data + (arg_0 & 0xffff) * sizeof(s_actor_view));
    if (local_0->hazard_type == 0 ||
        ((s_prop_node_view *)g_prop_references->data)[local_0->hazard_prop_index & 0xffff].state < 1 || local_0->is_hazard_attached)
        return (short)local_1;
    real local_2 = local_0->hazard_bounds_radius + 3.0f;
    if (local_0->hazard_midpoint_distance_squared > local_2 * local_2 || actor_has_uninterruptible_animation(arg_0) || local_0->unit_index == NONE)
        return (short)local_1;
    vector3f local_3;
    point3f *local_17 = &local_0->hazard_position;
    local_3.i = *(real *)((byte *)local_0 + 0x388) - local_17->x;
    local_3.j = *(real *)((byte *)local_0 + 0x38c) - local_17->y;
    local_3.k = *(real *)((byte *)local_0 + 0x390) - local_17->z;
    real local_4 = local_0->hazard_radius;
    real local_15 = point_to_segment_distance_squared(&local_0->position, local_17, &local_3);
    bool local_5 = local_15 < local_4 * local_4;
    actor_check_threat_path(arg_0, 0.0f, NULL, &local_5, NULL);
    if (local_5)
    {
        bool local_7 = false;
        real local_6 = ray_get_sphere_entry(&local_0->hazard_position, &local_3, &local_0->position, local_0->hazard_radius);
        if (local_6 < 3.402823466e38f)
            local_6 *= 1.5f;
        switch (local_0->hazard_type)
        {
        case 2:
            if (local_6 <= 0.0f && *(short *)((byte *)local_0 + 0x3ac) != NONE &&
                0.66f > (real)*(short *)((byte *)local_0 + 0x3ac) * g_game_time_globals->rate)
                local_7 = true;
            break;
        case 4:
            if (local_6 <= 0.0f && *(short *)((byte *)local_0 + 0x3ac) != NONE &&
                0.66f > (real)*(short *)((byte *)local_0 + 0x3ac) * g_game_time_globals->rate)
                local_7 = true;
            break;
        case 1:
            if (local_6 <= 0.0f && *(short *)((byte *)local_0 + 0x3ac) != NONE &&
                1.0f > (real)*(short *)((byte *)local_0 + 0x3ac) * g_game_time_globals->rate)
                local_7 = true;
            break;
        case 3:
            if (1.0f > local_6)
                local_7 = true;
            break;
        }
        long local_8;
        real local_9;
        point2f local_10;
        bool local_11;
        bool local_12 = actor_choose_dive_side(arg_0, (short *)&local_8, &local_9, &local_10, &local_11);
        if ((short)local_8 != NONE && *(bool *)((byte *)local_0 + 0x35c) && local_0->vehicle_index == NONE)
        {
            bool local_13 = false;
            switch (local_0->hazard_type)
            {
            case 2:
            case 4:
                local_13 = (local_12 || local_11) && 0.25f > local_6;
                break;
            case 1:
                if ((local_12 || local_11) && local_6 <= 0.0f)
                    local_13 = true;
                break;
            case 3:
                break;
            default:
                goto local_done;
            }
            if ((local_13 || local_7) && actor_try_dive_animation(arg_0, &local_10, (short)local_8, local_9, 0.0f))
            {
                s_character_dive_settings *local_14 = (s_character_dive_settings *)actor_get_character_evasion_settings(arg_0);
                ai_dialogue_request_actor_line(0x24, arg_0, NULL, NONE, NONE);
                if (local_14 && local_14->retreat_chance > 0.0f &&
                    local_14->retreat_chance > random_draw_fraction(&g_random_seeds->deterministic_seed))
                    local_1 = 0x38;
            }
        }
    }
local_done:
    return (short)local_1;
}
