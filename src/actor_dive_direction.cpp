// @flags /O2 /arch:SSE /Gr
/* Chooses the side to which an actor dives out of the way of a hazard. */

#include "base_definitions.h"
#include "ai_actor.h"
#include "path_sector_traces.h"
#include "vector_products.h"

union vector2f;
extern vector2f *g_real_math_unit_i2d;
real normalize2d(point2f *v);
bool actor_can_evade_along_direction(long actor_index, point2f const *direction, real distance,
    real vertical_distance, bool *vertical_out, s_path_trace_result *trace);

/* Measures squared distance to the segment. A segment at most 0.01 units long counts as its start. */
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

/* Normalizes the vector and returns its length. One shorter than 0.0001 stays as it is and counts as 0. */
PRIVATE __forceinline real vector2f_normalize_get_length(point2f *v)
{
    real length = (real)sqrt(v->y * v->y + v->x * v->x);
    if (!(fabs(length) < 0.0001f))
    {
        real inverse_length = 1.0f / length;
        v->x = inverse_length * v->x;
        v->y = inverse_length * v->y;
        return length;
    }
    return 0.0f;
}

// Returns true if the chosen dive clears the hazard or one of two possible dives is better.
// Side 0 means left, 1 right, 4 either and NONE neither. Neither trace allows a drop, so is_over_drop
// stays false. A nonpositive dive distance in the unit tag leaves the heading undefined.
// @retail 0x1a83e0
bool __stdcall actor_choose_dive_side(long actor_index, short *side, real *distance, point2f *heading, bool *is_over_drop)
{
    s_actor_view *actor = actor_get(actor_index);
    byte *unit_tag = g_tag_instances[ai_object_get(actor->unit_index)->definition_index & 0xffff].bytes;
    bool clears_path = false;
    bool ends_over_drop = false;
    short dive_side = NONE;
    real dive_distance = *(real *)(unit_tag + 0x124);
    point2f dive_heading;
    if (dive_distance > 0.0f)
    {
        /* Face against horizontal hazard motion. Below speed 1, face the hazard itself if possible. */
        dive_heading.x = -actor->hazard_velocity.i;
        dive_heading.y = -actor->hazard_velocity.j;
        if (vector2f_normalize_get_length(&dive_heading) < 1.0f)
        {
            dive_heading.x = actor->hazard_position.x - actor->position.x;
            dive_heading.y = actor->hazard_position.y - actor->position.y;
            if (normalize2d(&dive_heading) == 0.0f)
            {
                dive_heading = *(point2f const *)&actor->forward;
                if (normalize2d(&dive_heading) == 0.0f)
                    dive_heading = *(point2f const *)g_real_math_unit_i2d;
            }
        }
        vector3f hazard_path;
        vector3d_from_points3d(&actor->hazard_position, (point3f const *)((byte *)actor + 0x388), &hazard_path);
        point3f left_end;
        point3f right_end;
        vector3f left_direction;
        vector3f right_direction;
        left_direction.i = 0.0f - dive_heading.y;
        left_direction.j = dive_heading.x;
        left_direction.k = 0.0f;
        right_direction.i = dive_heading.y;
        right_direction.j = 0.0f - dive_heading.x;
        right_direction.k = 0.0f;
        point_offset_along_vector(&actor->position, &left_direction, dive_distance, &left_end);
        point_offset_along_vector(&actor->position, &right_direction, dive_distance, &right_end);
        bool is_left_over_drop;
        bool is_right_over_drop;
        s_path_trace_result trace;
        bool can_dive_left = actor_can_evade_along_direction(actor_index, (point2f const *)&left_direction, dive_distance, 0.0f, &is_left_over_drop, &trace);
        real left_clearance = (real)sqrt(point_segment_squared_distance(&left_end, &actor->hazard_position, &hazard_path));
        bool is_left_clear = can_dive_left && left_clearance > actor->hazard_radius;
        bool can_dive_right = actor_can_evade_along_direction(actor_index, (point2f const *)&right_direction, dive_distance, 0.0f, &is_right_over_drop, &trace);
        real right_clearance = (real)sqrt(point_segment_squared_distance(&right_end, &actor->hazard_position, &hazard_path));
        bool is_right_clear = can_dive_right && right_clearance > actor->hazard_radius;
        if (can_dive_left)
        {
            if (can_dive_right)
            {
                /* Prefer a side that alone clears the hazard or gains over 0.3 units of clearance. */
                real clearance_difference = left_clearance - right_clearance;
                if (is_left_over_drop > is_right_over_drop || is_left_clear > is_right_clear || clearance_difference > 0.3f)
                {
                    dive_side = 0;
                    ends_over_drop = is_left_over_drop;
                    clears_path = true;
                }
                else if (is_right_over_drop > is_left_over_drop || is_right_clear > is_left_clear || clearance_difference < -0.3f)
                {
                    dive_side = 1;
                    ends_over_drop = is_right_over_drop;
                    clears_path = true;
                }
                else
                {
                    dive_side = 4;
                    ends_over_drop = is_left_over_drop;
                    clears_path = is_left_clear;
                }
            }
            else
            {
                dive_side = 0;
                ends_over_drop = is_left_over_drop;
                clears_path = is_left_clear;
            }
        }
        else if (can_dive_right)
        {
            dive_side = 1;
            ends_over_drop = is_right_over_drop;
            clears_path = is_right_clear;
        }
    }
    *side = dive_side;
    *distance = dive_distance;
    *is_over_drop = ends_over_drop;
    *heading = dive_heading;
    return clears_path;
}
