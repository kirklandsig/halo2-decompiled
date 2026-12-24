// @flags /O2 /arch:SSE /Gr
/* The steering of one member of a flock: the forces that act on it, added up in order of importance, and the
   speed and heading that come of them. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_default_placement.h"
#include "object_tag_definitions.h"
#include "scenario_flocks.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>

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
void creature_control_set_defaults(s_creature_control_request *request);
void creature_set_controlled(long object_index, bool enabled);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
point3f *object_get_world_position(long object_index, point3f *result);
real vector3f_normalize_get_length(vector3f *vector);
vector3f *vector3f_get_up_for_forward(vector3f const *forward, vector3f *up);
void flock_compute_boundary_steering(s_scenario_flock const *definition, point3f *point,
    real *strength, vector3f *direction, bool horizontal_only, bool *moved);
void flock_compute_avoidance(s_flock_avoidance_state const *flock, s_flock_avoidance_settings const *definition,
    point3f const *member_position, vector3f *direction, real *strength, real *speed);
void ai_update_wander_direction(s_ai_wander_state *state, bool planar, real magnitude,
    real minimum_time, real maximum_time, vector3f *result);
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
/* The flock's definition in the scenario. The distances are in world units and neighbor_half_angle is in
   radians. */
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
// Drops the wander directions that point against a direction the member has to take.
PRIVATE __forceinline void flock_cancel_opposing_wander(s_flock_member_steering *member, vector3f const *direction)
{
    vector3f *current = &member->wander_state.current;
    vector3f *previous = &member->wander_state.previous;

    real projection = vector3d_dot_product_zyx(current, direction);
    if (projection < 0.0f)
        *current = *(vector3f *)g_real_math_origin3d;
    projection = vector3d_dot_product_zyx(previous, direction);
    if (projection < 0.0f)
        *previous = *(vector3f *)g_real_math_origin3d;
}

// Normalizes direction and trims this force in place to fit the remaining share of 3.
// Boundary and threat forces can already exceed that limit, so callers check the total first.
PRIVATE __forceinline void flock_add_steering_force(vector3f *heading, vector3f *direction,
    real *total_strength, real *strength)
{
    if (*total_strength + *strength > 3.0f) *strength = 3.0f - *total_strength;
    vector3f_normalize_get_length(direction);
    flock_add_direction(direction, *strength, heading);
    *total_strength += *strength;
}

__forceinline void object_get_forward(long object_index, vector3f *forward);

// Starts with the current heading and adds wander, boundary steering and threat avoidance.
// Separation, alignment, steering toward the neighbors' center and the destination then share
// whatever strength remains below 3, in that order.
// @retail 0x294380
void flock_member_update_steering(long flock_index, long member_object_index)
{
    s_flock_steering_view *flock = &((s_flock_steering_view *)g_ai_flock_pool->data)[flock_index & 0xffff];
    s_flock_steering_definition *definition = &((s_scenario_flock_steering_view *)g_scenario)->flocks[flock->definition_index];
    s_slot_object_view *creature = object_get(member_object_index);
    s_flock_member_steering *member = (s_flock_member_steering *)flock_object_get_member((s_flock_object *)creature);
    if (creature->parent_index != NONE || !member) return;
    point3f member_position;
    real total_strength = 0.0f;
    object_get_world_position(member_object_index, &member_position);
    vector3f movement = *g_real_math_zero_vector3d;
    bool is_ground_creature = !TEST_FIELD_BIT((((s_biped_movement const *)
        (g_tag_instances[creature->tag_index & 0xffff].bytes + 0xd4))->flags >> 4) & 1);
    real half_neighbor_radius = definition->neighbor_radius * 0.5f;
    point3f neighbor_position_sum = *g_real_math_origin3d;
    short neighbor_count = 0;
    vector3f alignment_direction = *g_real_math_zero_vector3d;
    vector3f separation_direction = *g_real_math_zero_vector3d;
    real nearest_distance = 3.402823466e38f;
    point3f nearest_position;
    real speed = definition->base_speed;
    real alignment_strength = 0.0f;
    real separation_strength = 0.0f;
    real avoidance_speed = 0.0f;
    vector3f heading;
    vector3f_scale(&creature->forward, definition->forward_weight, &heading);
    movement.i = 0.0f;
    movement.j = 0.0f;
    movement.k = 0.0f;
    // Only members within the viewing angle and radius count as neighbors.
    if (definition->neighbor_radius > 0.0f)
    {
        s_flock_member_iterator neighbor_iterator;
        neighbor_iterator.next_object_index = flock->first_member_index;
        neighbor_iterator.object_index = NONE;
        s_flock_object *neighbor_object;
        while ((neighbor_object = flock_member_iterator_next_inlined(&neighbor_iterator)) != NULL)
        {
            s_slot_object_view *neighbor = (s_slot_object_view *)neighbor_object;
            if (neighbor != creature)
            {
                point3f neighbor_position;
                object_get_world_position(neighbor_iterator.object_index, &neighbor_position);
                vector3f neighbor_offset;
                vector3d_from_points3d(&member_position, &neighbor_position, &neighbor_offset);
                real neighbor_distance = vector3f_normalize_get_length(&neighbor_offset);
                if (vector3d_dot_product_zyx(&neighbor_offset, &creature->forward) > (real)cos(definition->neighbor_half_angle))
                {
                    if (definition->neighbor_radius > neighbor_distance && neighbor_distance > 0.0f)
                    {
                        real inverse_distance_squared = 1.0f / (neighbor_distance * neighbor_distance);
                        real neighbor_alignment = definition->alignment_weight * inverse_distance_squared;
                        flock_add_direction(&neighbor->forward, neighbor_alignment, &alignment_direction);
                        alignment_strength += neighbor_alignment;
                        if (definition->separation_radius * definition->separation_radius > neighbor_distance * neighbor_distance)
                        {
                            real neighbor_separation = (inverse_distance_squared - 1.0f / (definition->separation_radius * definition->separation_radius)) * definition->separation_weight;
                            flock_add_direction(&neighbor_offset, -neighbor_separation, &separation_direction);
                            separation_strength += neighbor_separation;
                        }
                        vector3f_add((vector3f *)&neighbor_position_sum, (vector3f *)&neighbor_position, (vector3f *)&neighbor_position_sum);
                        neighbor_count++;
                    }
                    else if (nearest_distance > neighbor_distance)
                    {
                        nearest_distance = neighbor_distance;
                        nearest_position = neighbor_position;
                    }
                }
            }
        }
    }
    vector3f wander_direction;
    ai_update_wander_direction(&member->wander_state, is_ground_creature, definition->wander_magnitude,
        definition->minimum_wander_time, definition->maximum_wander_time, &wander_direction);
    if (is_ground_creature)
    {
        real wander_strength = vector3f_normalize_get_length(&wander_direction);
        if (wander_strength > 0.0f)
        {
            if (wander_strength > 3.0f) wander_strength = 3.0f;
            vector3f_normalize_get_length(&wander_direction);
            flock_add_direction(&wander_direction, wander_strength, &heading);
            total_strength = wander_strength;
        }
    }
    else
    {
        // Flying creatures add wander to the heading without counting it toward total strength.
        vector3f_add(&wander_direction, &heading, &heading);
    }
    bool was_moved = false;
    vector3f avoid_direction;
    real avoid_strength;
    flock_compute_boundary_steering((s_scenario_flock *)definition, &member_position, &avoid_strength, &avoid_direction, is_ground_creature, &was_moved);
    flock_add_direction(&avoid_direction, avoid_strength, &heading);
    total_strength += avoid_strength;
    if (was_moved) object_set_position_and_axes(member_object_index, &member_position, NULL, NULL, NULL, false);
    if (avoid_strength > 0.0f) flock_cancel_opposing_wander(member, &avoid_direction);
    else if (!is_ground_creature) heading.k -= creature->forward.k * definition->leveling_weight;
    vector3f path_direction;
    real path_strength = 0.0f;
    flock_compute_avoidance((s_flock_avoidance_state *)flock, (s_flock_avoidance_settings *)definition,
        &member_position, &path_direction, &path_strength, &avoidance_speed);
    if (path_strength > 0.0f)
    {
        flock_add_direction(&path_direction, path_strength, &heading);
        total_strength += path_strength;
        flock_cancel_opposing_wander(member, &path_direction);
    }
    if (neighbor_count > 0)
    {
        if (total_strength < 3.0f)
        {
            flock_add_steering_force(&heading, &separation_direction, &total_strength, &separation_strength);
            if (total_strength < 3.0f)
            {
                flock_add_steering_force(&heading, &alignment_direction, &total_strength, &alignment_strength);
                if (total_strength < 3.0f)
                {
                    real centre_weight = definition->cohesion_weight * (3.0f - total_strength);
                    point3f centre_position;
                    vector3f_scale((vector3f *)&neighbor_position_sum, 1.0f / neighbor_count, (vector3f *)&centre_position);
                    vector3f centre_offset;
                    vector3d_from_points3d(&member_position, &centre_position, &centre_offset);
                    real centre_distance = vector3f_normalize_get_length(&centre_offset);
                    if (centre_distance > definition->cohesion_start_distance)
                    {
                        if (definition->full_cohesion_distance > centre_distance)
                            centre_weight *= (centre_distance - definition->cohesion_start_distance) / (definition->full_cohesion_distance - definition->cohesion_start_distance);
                        flock_add_steering_force(&heading, &centre_offset, &total_strength, &centre_weight);
                    }
                    if (centre_distance > definition->neighbor_radius) speed = definition->maximum_speed;
                    else if (centre_distance > half_neighbor_radius)
                        speed += (definition->maximum_speed - speed) * (centre_distance - half_neighbor_radius) / (definition->neighbor_radius - half_neighbor_radius);
                }
            }
        }
    }
    else if (3.402823466e38f > nearest_distance)
    {
        // With no neighbors, steer toward the nearest member in view at maximum speed.
        // This force bypasses the strength limit and does not count toward the movement threshold.
        vector3f nearest_offset;
        vector3d_from_points3d(&member_position, &nearest_position, &nearest_offset);
        vector3f_normalize_get_length(&nearest_offset);
        flock_add_direction(&nearest_offset, definition->cohesion_weight, &heading);
        speed = definition->maximum_speed;
    }
    else speed = definition->base_speed;
    if (member->destination_index >= 0 && member->destination_index < definition->destination_count)
    {
        s_flock_destination *destination = &definition->destinations[member->destination_index];
        vector3f target_offset;
        vector3d_from_points3d(&member_position, &destination->position, &target_offset);
        real destination_distance = vector3f_normalize_get_length(&target_offset);
        // Only a positive distance inside the arrival radius marks the member for deletion.
        if (destination_distance > 0.0f)
        {
            real arrival_distance = 1.0f;
            if (destination->arrival_radius > 0.0f) arrival_distance = destination->arrival_radius;
            if (arrival_distance > destination_distance) member->is_pending_deletion = true;
            else
            {
                real target_strength = definition->destination_weight;
                if (total_strength < 3.0f) flock_add_steering_force(&heading, &target_offset, &total_strength, &target_strength);
            }
        }
    }
    if (!(speed > avoidance_speed)) speed = avoidance_speed;
    movement.i = speed;
    if (is_ground_creature) { movement.k = 0.0f; heading.k = 0.0f; }
    // Once moving, a member needs only 70 percent of the usual strength to keep moving.
    if (member->is_moving ? total_strength >= definition->movement_threshold * 0.7f : total_strength >= definition->movement_threshold)
    {
        if (vector3f_normalize_get_length(&heading) == 0.0f) object_get_facing_in_world(member_object_index, &heading, NULL);
        member->is_moving = true;
    }
    else
    {
        movement = *g_real_math_zero_vector3d;
        object_get_forward(member_object_index, &heading);
        member->is_moving = false;
    }
    s_creature_control_request request;
    creature_control_set_defaults(&request);
    *(vector3f *)request.control = movement;
    request.forward = heading;
    vector3f_get_up_for_forward(&heading, &request.up);
    creature_set_controlled(member_object_index, true);
    *(s_creature_control_request *)((byte *)object_get(member_object_index) + 0x13c) = request;
}
