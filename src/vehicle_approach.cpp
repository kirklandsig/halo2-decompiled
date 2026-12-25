// @flags /O2 /arch:SSE /Gr
/* Finds the point that an actor goes to when it wants to reach a seat or another place at a vehicle, so that
   the vehicle's body is not in the way. */

#include "base_definitions.h"
#include "object_datum.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "vector2f_products.h"
#include "vehicle_approach.h"
#include "view_projection_and_weather.h"
#include "path_sector_traces.h"

/* Only the material type is initialized before the ground probe. */
struct s_approach_ground_hit
{
    byte field_0[0x24];
    short material_type;
    byte field_26[0x5c - 0x26];
};

/* Planar helpers for the way around the vehicle. dot_product2d_j_first sums its j term first to match the
   original's code. */
static inline void vehicle_approach_left_perpendicular(vector2f const *in, vector2f *out)
{
    out->i = 0.0f - in->j;
    out->j = in->i;
}

static inline void vehicle_approach_reverse_offset(vector2f *v)
{
    v->i = 0.0f - v->i;
    v->j = 0.0f - v->j;
}

static inline real dot_product2d_j_first(vector2f const *a, vector2f const *b)
{
    real result = a->j * b->j;
    result += a->i * b->i;
    return result;
}

// Finds a way around the vehicle and returns false if the ground probe finds no path sector.
// With uses_point_directly, skips the probe, leaves sector_index untouched and always returns true.
// Both outputs sector_index and is_detour are optional. A detour is a sideways or upward offset.
// @retail 0x1badc0
bool __stdcall vehicle_find_approach_point(long actor_index, long object_index, point3f const *target_point,
    s_path_node_position *approach_point, long *sector_index, bool uses_point_directly, bool *is_detour)
{
    s_actor_view *actor = actor_get(actor_index);
    bool result = false;
    if (is_detour)
        *is_detour = false;
    if (!uses_point_directly)
    {
        point3f destination = *target_point;
        s_object_common_datum *vehicle = (s_object_common_datum *)object_get(object_index);
        point3f vehicle_center = vehicle->bounds_center;
        real vehicle_radius = vehicle->bounds_radius;
        point2f side_direction;
        (void)side_direction.x; // Written this way to match the original's code.
        vector3f target_to_center = *(vector3f const *)target_point;
        vector3f actor_to_center;
        vector3f actor_to_target;
        actor_to_center.i = vehicle_center.x - actor->position.x;
        actor_to_target.i = target_to_center.i - actor->position.x;
        actor_to_center.j = vehicle_center.y - actor->position.y;
        actor_to_target.j = target_to_center.j - actor->position.y;
        vector3d_from_points3d((point3f const *)&target_to_center, &vehicle_center, &target_to_center);
        real target_distance_squared = actor_to_target.j * actor_to_target.j + actor_to_target.i * actor_to_target.i;
        if (target_distance_squared > 0.0f)
        {
            real center_fraction = dot_product2d((vector2f const *)&actor_to_target, (vector2f const *)&actor_to_center) / target_distance_squared;
            // Project the center onto the horizontal route. If it falls ahead of the actor and less
            // than 20% of the route length beyond the target, aim 1.1 radii to the side of the center.
            if (center_fraction > 0.0f && center_fraction < 1.2f)
            {
                vehicle_approach_left_perpendicular((vector2f const *)&actor_to_target, (vector2f *)&side_direction);
                if (dot_product2d((vector2f const *)&actor_to_center, (vector2f const *)&side_direction) > 0.0f)
                    vehicle_approach_reverse_offset((vector2f *)&side_direction);
                if (normalize2d(&side_direction) > 0.0f)
                {
                    vehicle_radius *= 1.1f;
                    destination.x = side_direction.x * vehicle_radius + vehicle_center.x;
                    destination.y = side_direction.y * vehicle_radius + vehicle_center.y;
                    vector3f actor_to_destination;
                    actor_to_destination.i = destination.x - actor->position.x;
                    actor_to_destination.j = destination.y - actor->position.y;
                    actor_to_destination.k = destination.z - actor->position.z;
                    // This distance stays squared until the test below passes.
                    real destination_distance = actor_to_destination.k * actor_to_destination.k + actor_to_destination.j * actor_to_destination.j + actor_to_destination.i * actor_to_destination.i;
                    // For distances between 0.01 and 2 units, push the goal by the shortfall from 2.
                    // The push is perpendicular to the horizontal line from the target to the center.
                    if (destination_distance > 0.0001f && destination_distance < 4.0f)
                    {
                        destination_distance = (real)sqrt(destination_distance);
                        vector3f push_direction;
                        vehicle_approach_left_perpendicular((vector2f const *)&target_to_center, (vector2f *)&push_direction);
                        if (0.0f > dot_product2d_j_first((vector2f const *)&actor_to_destination, (vector2f const *)&push_direction))
                            vehicle_approach_reverse_offset((vector2f *)&push_direction);
                        push_direction.k = 0.0f;
                        if (normalize2d((point2f *)&push_direction) > 0.0f)
                        {
                            real push_distance = 2.0f - destination_distance;
                            destination.x += push_direction.i * push_distance;
                            destination.y += push_direction.j * push_distance;
                            destination.z += push_direction.k * push_distance;
                        }
                    }
                    if (is_detour)
                        *is_detour = true;
                }
            }
        }
        byte *level_section = (byte *)g_loaded_level_section;
        volatile long saved_pathfinding = 0; // Written this way to match the original's code.
        if (*(long *)(level_section + 0xc4) > 0)
            saved_pathfinding = *(long *)(level_section + 0xc8);
        s_approach_ground_hit ground_hit;
        ground_hit.material_type = NONE;
        long ground_sector_index = path_probe_ground_along_axis(g_real_math_up3d, &destination, (long *)approach_point, (s_collision_test_result *)&ground_hit);
        if (ground_sector_index != NONE)
        {
            result = true;
            if (sector_index)
                *sector_index = ground_sector_index;
        }
    }
    else
    {
        real x_offset = actor->position.x - target_point->x;
        real y_offset = actor->position.y - target_point->y;
        real flat_distance = (real)sqrt(y_offset * y_offset + x_offset * x_offset);
        // Until it is within 2 units, measured flat, the actor goes to the point 1 unit above the target.
        if (flat_distance > 2.0f)
        {
            approach_point->point.x = target_point->x + g_real_math_up3d->i;
            approach_point->point.y = target_point->y + g_real_math_up3d->j;
            approach_point->point.z = target_point->z + g_real_math_up3d->k;
            approach_point->output_index = NONE;
            if (is_detour)
                *is_detour = true;
        }
        else
        {
            approach_point->point = *target_point;
            approach_point->output_index = NONE;
        }
        result = true;
    }
    return result;
}
