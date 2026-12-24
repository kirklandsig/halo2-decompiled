#include "base_definitions.h"
#include "ai_actor.h"
#include "path_sector_traces.h"
#include "vector_products.h"

// @flags /O2 /arch:SSE /Gr

union vector2f;
extern vector2f *g_real_math_unit_i2d;
real normalize2d(point2f *arg_0);
bool actor_can_evade_along_direction(long arg_0, point2f const *arg_1, real arg_2,
    real arg_3, bool *arg_4, s_path_trace_result *arg_5);

PRIVATE __forceinline real point_segment_squared_distance(point3f const *point, point3f const *start, vector3f const *segment)
{
    real result;
    if (length_sq3f(segment) > 0.0001f)
    {
        vector3f v;
        vector3d_from_points3d(start, point, &v);
        real t = dot3f(&v, segment) / length_sq3f(segment);
        vector3f diff;
        point_offset_along_vector((point3f const *)&v, segment, -(t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t)), (point3f *)&diff);
        result = length_sq3f(&diff);
    }
    else
    {
        vector3f u;
        vector3d_from_points3d(point, start, &u);
        result = length_sq3f(&u);
    }
    return result;
}

PRIVATE __forceinline real vector2f_normalize_get_length(point2f *arg_0)
{
    real local_0 = (real)sqrt(arg_0->y * arg_0->y + arg_0->x * arg_0->x);
    if (!(fabs(local_0) < 0.0001f))
    {
        real local_1 = 1.0f / local_0;
        arg_0->x = local_1 * arg_0->x;
        arg_0->y = local_1 * arg_0->y;
        return local_0;
    }
    return 0.0f;
}

// Traces both possible dives and favors the side that clears the projected path of the threat.
// @retail 0x1a83e0
bool __stdcall actor_choose_dive_side(long arg_0, short *arg_1, real *arg_2, point2f *arg_3, bool *arg_4)
{
    s_actor_view *local_0 = actor_get(arg_0);
    byte *local_1 = g_tag_instances[ai_object_get(local_0->unit_index)->definition_index & 0xffff].bytes;
    bool local_3 = false;
    bool local_4 = false;
    short local_5 = NONE;
    real local_2 = *(real *)(local_1 + 0x124);
    point2f local_6;
    if (local_2 > 0.0f)
    {
        local_6.x = -local_0->hazard_velocity.i;
        local_6.y = -local_0->hazard_velocity.j;
        if (vector2f_normalize_get_length(&local_6) < 1.0f)
        {
            local_6.x = local_0->hazard_position.x - local_0->position.x;
            local_6.y = local_0->hazard_position.y - local_0->position.y;
            if (normalize2d(&local_6) == 0.0f)
            {
                local_6 = *(point2f const *)&local_0->forward;
                if (normalize2d(&local_6) == 0.0f)
                    local_6 = *(point2f const *)g_real_math_unit_i2d;
            }
        }
        vector3f local_7;
        vector3d_from_points3d(&local_0->hazard_position, (point3f const *)((byte *)local_0 + 0x388), &local_7);
        point3f local_8;
        point3f local_9;
        vector3f local_10;
        vector3f local_11;
        local_10.i = 0.0f - local_6.y;
        local_10.j = local_6.x;
        local_10.k = 0.0f;
        local_11.i = local_6.y;
        local_11.j = 0.0f - local_6.x;
        local_11.k = 0.0f;
        point_offset_along_vector(&local_0->position, &local_10, local_2, &local_8);
        point_offset_along_vector(&local_0->position, &local_11, local_2, &local_9);
        bool local_12;
        bool local_13;
        s_path_trace_result local_14;
        bool local_15 = actor_can_evade_along_direction(arg_0, (point2f const *)&local_10, local_2, 0.0f, &local_12, &local_14);
        real local_16 = (real)sqrt(point_segment_squared_distance(&local_8, &local_0->hazard_position, &local_7));
        bool local_17 = local_15 && local_16 > local_0->hazard_radius;
        bool local_18 = actor_can_evade_along_direction(arg_0, (point2f const *)&local_11, local_2, 0.0f, &local_13, &local_14);
        real local_19 = (real)sqrt(point_segment_squared_distance(&local_9, &local_0->hazard_position, &local_7));
        bool local_20 = local_18 && local_19 > local_0->hazard_radius;
        if (local_15)
        {
            if (local_18)
            {
                real local_21 = local_16 - local_19;
                if (local_12 > local_13 || local_17 > local_20 || local_21 > 0.3f)
                {
                    local_5 = 0;
                    local_4 = local_12;
                    local_3 = true;
                }
                else if (local_13 > local_12 || local_20 > local_17 || local_21 < -0.3f)
                {
                    local_5 = 1;
                    local_4 = local_13;
                    local_3 = true;
                }
                else
                {
                    local_5 = 4;
                    local_4 = local_12;
                    local_3 = local_17;
                }
            }
            else
            {
                local_5 = 0;
                local_4 = local_12;
                local_3 = local_17;
            }
        }
        else if (local_18)
        {
            local_5 = 1;
            local_4 = local_13;
            local_3 = local_20;
        }
    }
    *arg_1 = local_5;
    *arg_2 = local_2;
    *arg_4 = local_4;
    *arg_3 = local_6;
    return local_3;
}
