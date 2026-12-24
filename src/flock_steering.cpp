#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_default_placement.h"
#include "object_tag_definitions.h"
#include "scenario_flocks.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

struct s_scenario_flock;
struct s_flock_avoidance_state;
struct s_flock_avoidance_settings;
struct s_ai_wander_state
{
    short duration;
    short elapsed;
    vector3f current;
    vector3f previous;
};
struct s_creature_control_request
{
    long name0;
    long name4;
    bool enabled;
    byte unknown09[2];
    bool force;
    byte control[0xc];
    vector3f forward;
    vector3f up;
};
void creature_control_set_defaults(s_creature_control_request *arg_0);
void creature_set_controlled(long arg_0, bool arg_1);
void object_get_facing_in_world(long arg_0, vector3f *arg_1, vector3f *arg_2);
point3f *object_get_world_position(long arg_0, point3f *arg_1);
real vector3f_normalize_get_length(vector3f *arg_0);
vector3f *vector3f_get_up_for_forward(vector3f const *arg_0, vector3f *arg_1);
void flock_compute_boundary_steering(s_scenario_flock const *arg_0, point3f *arg_1,
    real *arg_2, vector3f *arg_3, bool arg_4, bool *arg_5);
void flock_compute_avoidance(s_flock_avoidance_state const *arg_0, s_flock_avoidance_settings const *arg_1,
    point3f const *arg_2, vector3f *arg_3, real *arg_4, real *arg_5);
void ai_update_wander_direction(s_ai_wander_state *arg_0, bool arg_1, real arg_2,
    real arg_3, real arg_4, vector3f *arg_5);
extern s_record_pool *g_ai_flock_pool;

struct s_flock_steering_view
{
    short field_0;
    short definition_index;
    long first_member_index;
    byte field_8[0x20];
};
struct s_flock_destination
{
    point3f position;
    real arrival_radius;
};
struct s_flock_steering_definition
{
    byte field_0[0x14];
    long destination_count;
    s_flock_destination *destinations;
    byte field_1c[0x18];
    real neighbor_radius, separation_radius, forward_weight, alignment_weight, separation_weight, leveling_weight;
    real destination_weight, neighbor_half_angle, base_speed, maximum_speed, cohesion_weight, cohesion_start_distance;
    real full_cohesion_distance, movement_threshold, field_6c, field_70, wander_magnitude, minimum_wander_time, maximum_wander_time;
    long field_80;
};
struct s_scenario_flock_steering_view
{
    byte field_0[0x354];
    s_flock_steering_definition *flocks;
};
struct s_flock_member_steering
{
    long field_0;
    short destination_index;
    byte field_6[2];
    long field_8;
    bool is_pending_deletion;
    bool is_moving;
    byte field_e[0xa];
    s_ai_wander_state wander_state;
};

inline void flock_add_direction(vector3f const *axis, real scale, vector3f *direction);
PRIVATE __forceinline void flock_cancel_opposing_wander(s_flock_member_steering *arg_0, vector3f const *arg_1)
{
    vector3f *current = &arg_0->wander_state.current;
    vector3f *previous = &arg_0->wander_state.previous;

    real projection = vector3d_dot_product_zyx(current, arg_1);
    if (projection < 0.0f)
        *current = *(vector3f *)g_real_math_origin3d;
    projection = vector3d_dot_product_zyx(previous, arg_1);
    if (projection < 0.0f)
        *previous = *(vector3f *)g_real_math_origin3d;
}
PRIVATE __forceinline void flock_add_steering_force(vector3f *arg_0, vector3f *arg_1,
    real *arg_2, real *arg_3)
{
    if (*arg_2 + *arg_3 > 3.0f) *arg_3 = 3.0f - *arg_2;
    vector3f_normalize_get_length(arg_1);
    flock_add_direction(arg_1, *arg_3, arg_0);
    *arg_2 += *arg_3;
}

__forceinline void object_get_forward(long object_index, vector3f *forward);

// Sets speed and heading for one member using neighbors, wandering, threats, boundaries and a destination.
// @retail 0x294380
void flock_member_update_steering(long arg_0, long arg_1)
{
    s_flock_steering_view *local_0 = &((s_flock_steering_view *)g_ai_flock_pool->data)[arg_0 & 0xffff];
    s_flock_steering_definition *local_1 = &((s_scenario_flock_steering_view *)g_scenario)->flocks[local_0->definition_index];
    s_slot_object_view *local_2 = object_get(arg_1);
    s_flock_member_steering *local_3 = (s_flock_member_steering *)flock_object_get_member((s_flock_object *)local_2);
    if (local_2->parent_index != NONE || !local_3) return;
    point3f local_4;
    real local_5 = 0.0f;
    /* arg_1 reread from its stack slot: keeps arg_0 arriving in eax, as retail */
    object_get_world_position(arg_1, &local_4);
    vector3f local_6 = *g_real_math_zero_vector3d;
    bool local_7 = !TEST_FIELD_BIT((((s_biped_movement const *)
        (g_tag_instances[local_2->tag_index & 0xffff].bytes + 0xd4))->flags >> 4) & 1);
    real local_8 = local_1->neighbor_radius * 0.5f;
    point3f local_9 = *g_real_math_origin3d;
    short local_15 = 0;
    vector3f local_13 = *g_real_math_zero_vector3d;
    vector3f local_14 = *g_real_math_zero_vector3d;
    real local_10 = 3.402823466e38f;
    point3f local_11;
    real local_12 = local_1->base_speed;
    real local_16 = 0.0f;
    real local_17 = 0.0f;
    real local_18 = 0.0f;
    vector3f local_19;
    vector3f_scale(&local_2->forward, local_1->forward_weight, &local_19);
    local_6.i = 0.0f;
    local_6.j = 0.0f;
    local_6.k = 0.0f;
    if (local_1->neighbor_radius > 0.0f)
    {
        s_flock_member_iterator local_20;
        local_20.next_object_index = local_0->first_member_index;
        local_20.object_index = NONE;
        s_flock_object *local_21;
        while ((local_21 = flock_member_iterator_next_inlined(&local_20)) != NULL)
        {
            s_slot_object_view *local_22 = (s_slot_object_view *)local_21;
            if (local_22 != local_2)
            {
                point3f local_24;
                object_get_world_position(local_20.object_index, &local_24);
                vector3f local_25;
                vector3d_from_points3d(&local_4, &local_24, &local_25);
                real local_26 = vector3f_normalize_get_length(&local_25);
                if (vector3d_dot_product_zyx(&local_25, &local_2->forward) > (real)cos(local_1->neighbor_half_angle))
                {
                    if (local_1->neighbor_radius > local_26 && local_26 > 0.0f)
                    {
                        real local_27 = 1.0f / (local_26 * local_26);
                        real local_28 = local_1->alignment_weight * local_27;
                        flock_add_direction(&local_22->forward, local_28, &local_13);
                        local_16 += local_28;
                        if (local_1->separation_radius * local_1->separation_radius > local_26 * local_26)
                        {
                            real local_29 = (local_27 - 1.0f / (local_1->separation_radius * local_1->separation_radius)) * local_1->separation_weight;
                            flock_add_direction(&local_25, -local_29, &local_14);
                            local_17 += local_29;
                        }
                        vector3f_add((vector3f *)&local_9, (vector3f *)&local_24, (vector3f *)&local_9);
                        local_15++;
                    }
                    else if (local_10 > local_26)
                    {
                        local_10 = local_26;
                        local_11 = local_24;
                    }
                }
            }
        }
    }
    vector3f wander_direction;
    ai_update_wander_direction(&local_3->wander_state, local_7, local_1->wander_magnitude,
        local_1->minimum_wander_time, local_1->maximum_wander_time, &wander_direction);
    if (local_7)
    {
        real wander_strength = vector3f_normalize_get_length(&wander_direction);
        if (wander_strength > 0.0f)
        {
            if (wander_strength > 3.0f) wander_strength = 3.0f;
            vector3f_normalize_get_length(&wander_direction);
            flock_add_direction(&wander_direction, wander_strength, &local_19);
            local_5 = wander_strength;
        }
    }
    else
    {
        vector3f_add(&wander_direction, &local_19, &local_19);
    }
    bool local_32 = false;
    vector3f avoid_direction;
    real avoid_strength;
    flock_compute_boundary_steering((s_scenario_flock *)local_1, &local_4, &avoid_strength, &avoid_direction, local_7, &local_32);
    flock_add_direction(&avoid_direction, avoid_strength, &local_19);
    local_5 += avoid_strength;
    if (local_32) object_set_position_and_axes(arg_1, &local_4, NULL, NULL, NULL, false);
    if (avoid_strength > 0.0f) flock_cancel_opposing_wander(local_3, &avoid_direction);
    else if (!local_7) local_19.k -= local_2->forward.k * local_1->leveling_weight;
    vector3f path_direction;
    real path_strength = 0.0f;
    flock_compute_avoidance((s_flock_avoidance_state *)local_0, (s_flock_avoidance_settings *)local_1,
        &local_4, &path_direction, &path_strength, &local_18);
    if (path_strength > 0.0f)
    {
        flock_add_direction(&path_direction, path_strength, &local_19);
        local_5 += path_strength;
        flock_cancel_opposing_wander(local_3, &path_direction);
    }
    if (local_15 > 0)
    {
        if (local_5 < 3.0f)
        {
            flock_add_steering_force(&local_19, &local_14, &local_5, &local_17);
            if (local_5 < 3.0f)
            {
                flock_add_steering_force(&local_19, &local_13, &local_5, &local_16);
                if (local_5 < 3.0f)
                {
                    real centre_weight = local_1->cohesion_weight * (3.0f - local_5);
                    point3f local_40;
                    vector3f_scale((vector3f *)&local_9, 1.0f / local_15, (vector3f *)&local_40);
                    vector3f centre_offset;
                    vector3d_from_points3d(&local_4, &local_40, &centre_offset);
                    real local_35 = vector3f_normalize_get_length(&centre_offset);
                    if (local_35 > local_1->cohesion_start_distance)
                    {
                        if (local_1->full_cohesion_distance > local_35)
                            centre_weight *= (local_35 - local_1->cohesion_start_distance) / (local_1->full_cohesion_distance - local_1->cohesion_start_distance);
                        flock_add_steering_force(&local_19, &centre_offset, &local_5, &centre_weight);
                    }
                    if (local_35 > local_1->neighbor_radius) local_12 = local_1->maximum_speed;
                    else if (local_35 > local_8)
                        local_12 += (local_1->maximum_speed - local_12) * (local_35 - local_8) / (local_1->neighbor_radius - local_8);
                }
            }
        }
    }
    else if (3.402823466e38f > local_10)
    {
        vector3f nearest_offset;
        vector3d_from_points3d(&local_4, &local_11, &nearest_offset);
        vector3f_normalize_get_length(&nearest_offset);
        flock_add_direction(&nearest_offset, local_1->cohesion_weight, &local_19);
        local_12 = local_1->maximum_speed;
    }
    else local_12 = local_1->base_speed;
    if (local_3->destination_index >= 0 && local_3->destination_index < local_1->destination_count)
    {
        s_flock_destination *local_36 = &local_1->destinations[local_3->destination_index];
        vector3f target_offset;
        vector3d_from_points3d(&local_4, &local_36->position, &target_offset);
        real local_37 = vector3f_normalize_get_length(&target_offset);
        if (local_37 > 0.0f)
        {
            real local_38 = 1.0f;
            if (local_36->arrival_radius > 0.0f) local_38 = local_36->arrival_radius;
            if (local_38 > local_37) local_3->is_pending_deletion = true;
            else
            {
                real target_strength = local_1->destination_weight;
                if (local_5 < 3.0f) flock_add_steering_force(&local_19, &target_offset, &local_5, &target_strength);
            }
        }
    }
    if (!(local_12 > local_18)) local_12 = local_18;
    local_6.i = local_12;
    if (local_7) { local_6.k = 0.0f; local_19.k = 0.0f; }
    if (local_3->is_moving ? local_5 >= local_1->movement_threshold * 0.7f : local_5 >= local_1->movement_threshold)
    {
        if (vector3f_normalize_get_length(&local_19) == 0.0f) object_get_facing_in_world(arg_1, &local_19, NULL);
        local_3->is_moving = true;
    }
    else
    {
        local_6 = *g_real_math_zero_vector3d;
        object_get_forward(arg_1, &local_19);
        local_3->is_moving = false;
    }
    s_creature_control_request local_39;
    creature_control_set_defaults(&local_39);
    *(vector3f *)local_39.control = local_6;
    local_39.forward = local_19;
    vector3f_get_up_for_forward(&local_19, &local_39.up);
    creature_set_controlled(arg_1, true);
    *(s_creature_control_request *)((byte *)object_get(arg_1) + 0x13c) = local_39;
}
