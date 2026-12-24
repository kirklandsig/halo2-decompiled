#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "firing_position_ownership.h"
#include "path_point_positions.h"
#include "bit_vector.h"
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_collision_test_result;
bool __stdcall collision_trace_line(long, point3f const *, vector3f const *,
    long, long, s_collision_test_result *);

struct s_flight_path_hit
{
    long field_0;
    real hit_fraction;
    byte field_8[0x24 - 8];
    short material_type;
    byte field_26[0x5c - 0x26];
};

// Tests a flight segment for obstacles, ignoring two specified objects and hits very near the destination.
// @retail 0x29dd50
bool path_is_flight_segment_clear(point3f const *arg_0, point3f const *arg_1, long arg_2, long arg_3)
{
    s_flight_path_hit local_1;
    local_1.material_type = NONE;
    bool local_2 = true;
    vector3f local_0;
    local_0.i = arg_1->x - arg_0->x;
    local_0.j = arg_1->y - arg_0->y;
    local_0.k = arg_1->z - arg_0->z;
    if (collision_trace_line(0x1808c2d, arg_0, &local_0, arg_2, arg_3,
        (s_collision_test_result *)&local_1) && !(local_1.hit_fraction >= 1.0f))
    {
        real local_3 = arg_1->x - arg_0->x;
        real local_4 = arg_1->y - arg_0->y;
        real local_5 = arg_1->z - arg_0->z;
        real local_6 = 1.0f - local_1.hit_fraction;
        if (! (0.1f > (local_4 * local_4 + (local_3 * local_3 + local_5 * local_5)) * (local_6 * local_6)))
            local_2 = false;
    }
    return local_2;
}

struct s_flight_point_reachability
{
    short group_index;
    short point_index;
    short access_state;
};
struct s_flight_reachability_cache
{
    s_flight_point_reachability points[30];
    short point_count;
};
struct s_flight_waypoint_group { long field_0; point3f *points; };
struct s_flight_group_lookup { byte field_0[0x44]; s_flight_waypoint_group *waypoint_groups; };
struct s_pathfinding_flight_routes { byte field_0[0x6c]; long group_table_count; s_flight_group_lookup *group_tables; };
struct s_structure_flight_navigation { byte field_0[0xc4]; long pathfinding_count; s_pathfinding_flight_routes *pathfinding; };

// Returns the cached waypoint state, testing the line to the point first if it has not been checked.
// @retail 0x29de20
short path_get_flight_point_access(short arg_1, point3f const *arg_2, s_flight_reachability_cache *arg_0, long arg_3)
{
    s_flight_point_reachability *local_0 = &arg_0->points[arg_1];
    short local_3 = local_0->access_state;
    if (local_3 == 0)
    {
        s_structure_flight_navigation *local_1 = (s_structure_flight_navigation *)g_loaded_level_section;
        s_pathfinding_flight_routes *local_2 = NULL;
        if (local_1->pathfinding_count > 0) local_2 = local_1->pathfinding;
        local_3 = 2;
        if (local_2 && local_2->group_table_count > 0)
        {
            point3f *local_4 = &local_2->group_tables->waypoint_groups[local_0->group_index].points[local_0->point_index];
            local_3 = path_is_flight_segment_clear(arg_2, local_4, arg_3, NONE) ? 1 : 2;
        }
        local_0->access_state = local_3;
    }
    return local_3;
}

// Checks whether any waypoint in a flight group is reachable, using cached results before new traces.
// @retail 0x29de90
bool __stdcall path_group_has_reachable_point(long arg_0, point3f const *arg_1, long arg_2, s_flight_reachability_cache *arg_3)
{
    (void)&arg_0;
    bool local_0 = false;
    bool local_1 = false;
    for (short local_2 = 0; local_2 < arg_3->point_count; ++local_2)
    {
        if (arg_3->points[local_2].group_index == arg_0)
        {
            local_1 = true;
            if (arg_3->points[local_2].access_state == 1)
                local_0 = true;
        }
    }
    if (!local_0 && local_1)
    {
        for (short local_3 = 0; local_3 < arg_3->point_count; ++local_3)
            if (arg_3->points[local_3].group_index == arg_0 &&
                path_get_flight_point_access(local_3, arg_1, arg_3, arg_2) == 1)
            {
                local_0 = true;
                break;
            }
    }
    return local_0;
}

struct s_flight_waypoint_link { short group_index; short field_2; };
struct s_flight_access_area { byte field_0[0x80]; long waypoint_link_count; s_flight_waypoint_link *waypoint_links; };
struct s_flight_access_zone { byte field_0[0x30]; long area_count; s_flight_access_area *areas; };
struct s_scenario_flight_access { byte field_0[0x168]; long zone_count; s_flight_access_zone *zones; };

// Checks whether any flight group linked to the firing area has a reachable waypoint.
// @retail 0x29df30
bool __stdcall firing_position_has_reachable_waypoint(point3f const *arg_0, long arg_1, s_reference arg_2, s_flight_reachability_cache *arg_3)
{
    bool local_0 = false;
    short local_1 = arg_2.block_or_type;
    if (!(local_1 & 0x8000))
    {
        s_firing_position_definition_view *local_2 = firing_position_resolve_reference(arg_2);
        if (local_2 && local_1 >= 0)
        {
            s_scenario_flight_access *local_3 = (s_scenario_flight_access *)g_scenario;
            if (local_1 < local_3->zone_count)
            {
                s_flight_access_zone *local_4 = &local_3->zones[(word)local_1];
                short local_10 = local_2->area_index;
                if (local_10 >= 0 && local_10 < local_4->area_count)
                {
                    s_flight_access_area *local_5 = &local_4->areas[local_10];
                    dword local_6[2];
                    memset(local_6, 0, sizeof(local_6));
                    for (short local_7 = 0; local_7 < local_5->waypoint_link_count; ++local_7)
                    {
                        s_flight_waypoint_link *local_9 = &local_5->waypoint_links[local_7];
                        if (!bit_vector_test(local_6, local_9->group_index))
                        {
                            bit_vector_set(local_6, local_9->group_index, true);
                            if (path_group_has_reachable_point(local_9->group_index, arg_0, arg_1, arg_3))
                            {
                                local_0 = true;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
    return local_0;
}

struct s_firing_position_path_point { point3f point; short output_index; };
struct s_firing_position_source_record;

PRIVATE __forceinline long firing_position_reference_value(s_reference arg_0)
{
    return *(long *)&arg_0;
}

// Checks for a clear flight to a firing position or a reachable waypoint in a linked group.
// @retail 0x29e050
bool firing_position_has_flight_access(byte *arg_0, long arg_1, s_firing_position_source_record *arg_2,
    s_reference arg_3, long *arg_4)
{
    bool local_4 = false;
    point3f local_0;
    s_firing_position_path_point *local_3 = (s_firing_position_path_point *)arg_2;
    if (local_3->output_index == NONE || !path_node_point_to_world(local_3->output_index, &local_3->point, &local_0))
        local_0 = local_3->point;
    bool local_1 = !path_is_flight_segment_clear((point3f *)arg_0, &local_0, arg_1, NONE);
    if (local_1 && arg_4 && firing_position_reference_value(arg_3) != firing_position_reference_value(g_firing_position_none) &&
        !(arg_3.block_or_type & 0x8000))
        local_1 = !firing_position_has_reachable_waypoint((point3f *)arg_0, arg_1, arg_3, (s_flight_reachability_cache *)arg_4);
    if (!local_1) local_4 = true;
    return local_4;
}
