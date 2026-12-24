// @flags /O2 /Ob1 /arch:SSE /Gr
/* Tells whether a flying actor can get to a place in a straight line: to a point, to a flight point of the
   level, or to a firing position, directly or by way of the flight points linked to its area. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "firing_position_ownership.h"
#include "path_point_positions.h"
#include "bit_vector.h"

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

// Tests the straight line between two points for obstacles other than the two given objects. A hit less than
// about 0.32 units before the target does not count (its squared distance is compared with 0.1).
// @retail 0x29dd50
bool path_is_flight_segment_clear(point3f const *origin, point3f const *target, long ignored_object_index, long second_ignored_object_index)
{
    s_flight_path_hit hit;
    hit.material_type = NONE;
    bool is_clear = true;
    vector3f segment;
    segment.i = target->x - origin->x;
    segment.j = target->y - origin->y;
    segment.k = target->z - origin->z;
    if (collision_trace_line(0x1808c2d, origin, &segment, ignored_object_index, second_ignored_object_index,
        (s_collision_test_result *)&hit) && !(hit.hit_fraction >= 1.0f))
    {
        real offset_x = target->x - origin->x;
        real offset_y = target->y - origin->y;
        real offset_z = target->z - origin->z;
        real remaining_fraction = 1.0f - hit.hit_fraction;
        if (! (0.1f > (offset_y * offset_y + (offset_x * offset_x + offset_z * offset_z)) * (remaining_fraction * remaining_fraction)))
            is_clear = false;
    }
    return is_clear;
}

/* A flight point and what is known of it from the actor's place. access_state is 0 untested, 1 clear and
   2 blocked. */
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

// Returns whether a flight point in the cache is clear (1) or blocked (2), and tests the line to it if that
// is not known yet. The point counts as blocked when the level has no flight points.
// @retail 0x29de20
short path_get_flight_point_access(short cached_index, point3f const *origin, s_flight_reachability_cache *reachability, long ignored_object_index)
{
    s_flight_point_reachability *cached_point = &reachability->points[cached_index];
    short access = cached_point->access_state;
    if (access == 0)
    {
        s_structure_flight_navigation *structure = (s_structure_flight_navigation *)g_loaded_level_section;
        s_pathfinding_flight_routes *flight_routes = NULL;
        if (structure->pathfinding_count > 0) flight_routes = structure->pathfinding;
        access = 2;
        if (flight_routes && flight_routes->group_table_count > 0)
        {
            point3f *waypoint_position = &flight_routes->group_tables->waypoint_groups[cached_point->group_index].points[cached_point->point_index];
            access = path_is_flight_segment_clear(origin, waypoint_position, ignored_object_index, NONE) ? 1 : 2;
        }
        cached_point->access_state = access;
    }
    return access;
}

// Tells whether any flight point of a group is clear. It looks for a point already known to be clear before
// it tests new ones. A group that is not in the cache counts as out of reach.
// @retail 0x29de90
bool __stdcall path_group_has_reachable_point(long group, point3f const *origin, long ignored_object_index, s_flight_reachability_cache *reachability)
{
    (void)&group; // Written this way to match the original's code.
    bool is_reachable = false;
    bool is_group_cached = false;
    for (short cached_index = 0; cached_index < reachability->point_count; ++cached_index)
    {
        if (reachability->points[cached_index].group_index == group)
        {
            is_group_cached = true;
            if (reachability->points[cached_index].access_state == 1)
                is_reachable = true;
        }
    }
    if (!is_reachable && is_group_cached)
    {
        for (short tested_index = 0; tested_index < reachability->point_count; ++tested_index)
            if (reachability->points[tested_index].group_index == group &&
                path_get_flight_point_access(tested_index, origin, reachability, ignored_object_index) == 1)
            {
                is_reachable = true;
                break;
            }
    }
    return is_reachable;
}

struct s_flight_waypoint_link { short group_index; short field_2; };
struct s_flight_access_area { byte field_0[0x80]; long waypoint_link_count; s_flight_waypoint_link *waypoint_links; };
struct s_flight_access_zone { byte field_0[0x30]; long area_count; s_flight_access_area *areas; };
struct s_scenario_flight_access { byte field_0[0x168]; long zone_count; s_flight_access_zone *zones; };

// Tells whether any flight group linked to the area of a firing position has a clear flight point. The
// reference must name a position in a zone of the scenario; bit 15 of block_or_type marks other kinds.
// tested_groups has a bit for each of 64 groups, so that no group is tested twice.
// @retail 0x29df30
bool __stdcall firing_position_has_reachable_waypoint(point3f const *origin, long ignored_object_index, s_reference firing_position, s_flight_reachability_cache *reachability)
{
    bool is_reachable = false;
    short zone_index = firing_position.block_or_type;
    if (!(zone_index & 0x8000))
    {
        s_firing_position_definition_view *position_definition = firing_position_resolve_reference(firing_position);
        if (position_definition && zone_index >= 0)
        {
            s_scenario_flight_access *scenario = (s_scenario_flight_access *)g_scenario;
            if (zone_index < scenario->zone_count)
            {
                s_flight_access_zone *zone = &scenario->zones[(word)zone_index];
                short position_area = position_definition->area_index;
                if (position_area >= 0 && position_area < zone->area_count)
                {
                    s_flight_access_area *area = &zone->areas[position_area];
                    dword tested_groups[2];
                    memset(tested_groups, 0, sizeof(tested_groups));
                    for (short link_index = 0; link_index < area->waypoint_link_count; ++link_index)
                    {
                        s_flight_waypoint_link *link = &area->waypoint_links[link_index];
                        if (!bit_vector_test(tested_groups, link->group_index))
                        {
                            bit_vector_set(tested_groups, link->group_index, true);
                            if (path_group_has_reachable_point(link->group_index, origin, ignored_object_index, reachability))
                            {
                                is_reachable = true;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
    return is_reachable;
}

struct s_firing_position_path_point { point3f point; short output_index; };
struct s_firing_position_source_record;

// Both halves of a reference as one number, to compare two of them at once.
PRIVATE __forceinline long firing_position_reference_value(s_reference reference)
{
    return *(long *)&reference;
}

// Tells whether an actor can fly to a firing position: in a straight line, or by way of a clear flight point
// in a group linked to its area. origin is a point3f. Without a cache (reachability is NULL) or a valid
// reference only the straight line counts.
// @retail 0x29e050
bool firing_position_has_flight_access(byte *origin, long ignored_object_index, s_firing_position_source_record *position_record,
    s_reference reference, long *reachability)
{
    bool has_access = false;
    point3f target_position;
    s_firing_position_path_point *path_point = (s_firing_position_path_point *)position_record;
    if (path_point->output_index == NONE || !path_node_point_to_world(path_point->output_index, &path_point->point, &target_position))
        target_position = path_point->point;
    bool is_blocked = !path_is_flight_segment_clear((point3f *)origin, &target_position, ignored_object_index, NONE);
    if (is_blocked && reachability && firing_position_reference_value(reference) != firing_position_reference_value(g_firing_position_none) &&
        !(reference.block_or_type & 0x8000))
        is_blocked = !firing_position_has_reachable_waypoint((point3f *)origin, ignored_object_index, reference, (s_flight_reachability_cache *)reachability);
    if (!is_blocked) has_access = true;
    return has_access;
}
