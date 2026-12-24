#include "base_definitions.h"
#include "globals.h"
#include "firing_position_ownership.h"
#include "path_point_positions.h"
#include "slot_handler.h"
#include "bit_vector.h"
#include <math.h>
#include <string.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_flight_point_reachability { short field_0; short field_2; short field_4; };
struct s_flight_reachability_cache { s_flight_point_reachability field_0[30]; short field_b4; };
short path_get_flight_point_access(short arg_1, point3f const *arg_2, s_flight_reachability_cache *arg_0, long arg_3);

struct s_flight_path_group { long field_0; point3f *field_4; };
struct s_flight_path_group_table { byte field_0[0x40]; long field_40; s_flight_path_group *field_44; };
struct s_pathfinding_flight_block { byte field_0[0x6c]; long field_6c; s_flight_path_group_table *field_70; };
struct s_structure_flight_paths_view { byte field_0[0xc4]; long field_c4; s_pathfinding_flight_block *field_c8; };
struct s_area_flight_point_link { short field_0; short field_2; };
struct s_firing_area_flight_links { byte field_0[0x80]; long field_80; s_area_flight_point_link *field_84; };
struct s_flight_path_zone
{
    byte field_0[0x24];
    short field_24;
    byte field_26[0xa];
    long field_30;
    s_firing_area_flight_links *field_34;
};
struct s_scenario_flight_zones { byte field_0[0x168]; long field_168; s_flight_path_zone *field_16c; };
struct s_flight_path_step
{
    short field_0;
    short field_2;
    long field_4;
    short field_8;
    byte field_a[2];
    s_path_node_position field_c;
};
struct s_flight_path_result
{
    bool field_0;
    byte field_1[3];
    s_path_node_position field_4;
    long field_14;
    real field_18;
    point3f field_1c;
    short field_28;
    byte field_2a[2];
    bool field_2c;
    char field_2d;
    bool field_2e;
    byte field_2f;
    s_flight_path_step field_30[5];
    byte field_bc[8];
};

PRIVATE __forceinline real path_waypoint_distance_squared(point3f const *arg_0, point3f const *arg_1)
{
    real local_0 = arg_1->x - arg_0->x;
    real local_1 = arg_1->y - arg_0->y;
    real local_2 = arg_1->z - arg_0->z;
    /* retail adds (y*y + z*z) first, then x*x (0x29e316-0x29e32c) */
    return local_0 * local_0 + (local_1 * local_1 + local_2 * local_2);
}
PRIVATE __forceinline void path_initialize_world_step(s_flight_path_step *arg_0, point3f const *arg_1)
{
    arg_0->field_0 = NONE;
    arg_0->field_8 = NONE;
    arg_0->field_c.point = *arg_1;
    arg_0->field_c.output_index = NONE;
    arg_0->field_4 = NONE;
    arg_0->field_2 = 0;
}

PRIVATE __forceinline real path_waypoint_distance(point3f const *arg_0, point3f const *arg_1)
{
    real local_0 = arg_0->x - arg_1->x;
    real local_1 = arg_0->y - arg_1->y;
    real local_2 = arg_0->z - arg_1->z;
    return (real)sqrt(local_2 * local_2 + local_1 * local_1 + local_0 * local_0);
}
/* Finds, among the path groups linked from the reference's marker, the point
   nearest the marker and walks the group's points from it both ways
   for the shortest route to arg_0 that the table (arg_3) allows; the chosen
   points, and the marker when there is room, go to arg_4's entries.

   Forms retail's bytes show (matched in round 225; each alone scores worse):
   - the start copy local_29 has a 4-byte home (0x29e3e4, 0x29e482) and the found
     flag local_32 takes the dead by-value argument slot (0x29e3dc, 0x29e593);
   - the record index local_33 is computed ahead of the walk and again after each
     step (`mov eax, [esp+0x20]; add ebp, edx; add eax, ebp` at 0x29e59e), not
     inside the body;
   - the no-selection exit stores the false result again (0x29e719);
   - 0x29de20 takes (index, point, table, arg): retail sets the table (ECX,
     0x29e568) before the point (ESI, 0x29e56a), last to first in the declared
     order;
   - the output loop forms the record pointer before the count is cleared
     (`movsx edx, ax` at 0x29e618) and the output entry before the point;
   - the three lengths sum their squares in three different orders: (z, y, x)
     at the pass start (0x29e3e8, the helper above), (y, x, z) at a visited
     point (0x29e490) and (x, z, y) for both pair lengths (0x29e50d, 0x29e52d);
     one helper body gives one order at every site, so the two later sums are
     written at their sites (the compiler adds a vector local's squares last
     to first, so each is written in the reverse of retail's order). */
// @retail 0x29e0f0
bool __stdcall path_find_firing_position_detour(point3f const *arg_0, long arg_1, s_reference arg_2,
    s_flight_reachability_cache *arg_3, s_flight_path_result *arg_4)
{
    short local_0 = NONE;
    short local_1 = NONE;
    short local_2 = NONE;
    real best_distance = 3.402823466e38f;
    bool local_4 = false;
    s_structure_flight_paths_view *local_5 = (s_structure_flight_paths_view *)g_loaded_level_section;
    s_pathfinding_flight_block *local_6 = NULL;
    if (local_5->field_c4 > 0) local_6 = local_5->field_c8;
    if (local_6 && local_6->field_6c > 0 && !(arg_2.unknown2 & 0x8000) && arg_2.unknown2 >= 0)
    {
        if (arg_2.unknown2 < ((s_scenario_flight_zones *)g_scenario)->field_168)
        {
            s_firing_position_definition_view *local_8 = firing_position_resolve_reference(arg_2);
            if (local_8)
            {
                s_flight_path_zone *local_9 = &((s_scenario_flight_zones *)g_scenario)->field_16c[(word)arg_2.unknown2];
                if (local_8->unknown10 >= 0 && local_8->unknown10 < local_9->field_30 && local_9->field_24 == g_scenario_loaded_structure)
                {
                    s_firing_area_flight_links *local_10 = &local_9->field_34[local_8->unknown10];
                    s_flight_path_group_table *local_11 = local_6->field_70;
                    point3f marker_position;
                    path_point_get_world_position((s_path_node_position const *)local_8, &marker_position);
                    dword visited_groups[2];
                    memset(visited_groups, 0, sizeof(visited_groups));
                    for (short local_14 = 0; local_14 < local_10->field_80; ++local_14)
                    {
                        long local_15;
                        if (bit_vector_test(visited_groups, local_10->field_84[local_14].field_0)) continue;
                        local_15 = local_10->field_84[local_14].field_0;
                        if (local_15 < 0 || local_15 >= local_11->field_40) continue;
                        bit_vector_set(visited_groups, local_15, true);
                        dword visited_points[1] = {0};
                        short local_17 = local_10->field_84[local_14].field_2;
                        short local_18 = local_17;
                        short local_19 = NONE;
                        short local_20 = NONE;
                        real local_21 = 3.402823466e38f;
                        s_flight_path_group *local_22 = &local_11->field_44[local_15];
                        for (short local_23 = local_14; local_23 < local_10->field_80 && local_10->field_84[local_23].field_0 == local_15; ++local_23)
                        {
                            local_18 = local_10->field_84[local_23].field_2;
                            visited_points[local_18 >> 5] |= 1 << (local_18 & 31);
                            if (local_18 >= 0 && local_18 < local_22->field_0)
                            {
                                real local_24 = path_waypoint_distance_squared(&marker_position, &local_22->field_4[local_18]);
                                if (local_21 > local_24) { local_21 = local_24; local_19 = local_18; }
                            }
                        }
                        if (local_19 == NONE) continue;
                        for (short local_25 = 0; local_25 < arg_3->field_b4; ++local_25)
                            if (arg_3->field_0[local_25].field_0 == local_15) { local_20 = local_25; break; }
                        short local_26 = 1;
                        short local_28 = local_19;
                        for (short local_27 = 0; local_27 < 2; ++local_27)
                        {
                            bool local_32 = false;
                            short local_29 = local_19;
                            point3f *local_30 = &local_22->field_4[local_19];
                            real local_31 = path_waypoint_distance(&marker_position, local_30);
                            short local_33 = local_20 + local_28;
                            while (local_28 >= 0 && local_28 < local_22->field_0)
                            {
                                if (local_32 && ((local_27 == 0 && local_28 > local_18) || (local_27 == 1 && local_28 < local_17))) break;
                                if (visited_points[local_28 >> 5] & (1 << (local_28 & 31)))
                                {
                                    local_30 = &local_22->field_4[local_28];
                                    local_29 = local_28;
                                    /* retail sums the squares here as (y, x, z) */
                                    vector3f to_marker;
                                    vector3d_from_points3d(local_30, &marker_position, &to_marker);
                                    local_31 = (real)sqrt(to_marker.k * to_marker.k + to_marker.i * to_marker.i + to_marker.j * to_marker.j);
                                }
                                if (local_33 >= 0 && local_33 < arg_3->field_b4 && arg_3->field_0[local_33].field_4 != 2)
                                {
                                    point3f *local_34 = &local_22->field_4[local_28];
                                    /* retail sums both pairs' squares as (x, z, y) */
                                    vector3f to_point;
                                    vector3f to_previous;
                                    vector3d_from_points3d(arg_0, local_34, &to_point);
                                    vector3d_from_points3d(local_34, local_30, &to_previous);
                                    real local_35 = (real)sqrt(to_point.j * to_point.j + to_point.k * to_point.k + to_point.i * to_point.i) +
                                        (real)sqrt(to_previous.j * to_previous.j + to_previous.k * to_previous.k + to_previous.i * to_previous.i) +
                                        local_31;
                                    if (best_distance > local_35 && path_get_flight_point_access(local_33, arg_0, arg_3, arg_1) == 1)
                                    {
                                        best_distance = local_35;
                                        local_0 = local_15;
                                        local_1 = local_28;
                                        local_2 = local_29;
                                        local_32 = true;
                                    }
                                }
                                local_28 += local_26;
                                local_33 = local_20 + local_28;
                            }
                            local_26 = -local_26;
                            local_28 = local_19 + local_26;
                        }
                    }
                    if (local_0 != NONE && local_1 != NONE && local_2 != NONE)
                    {
                        s_flight_path_group *record = &local_11->field_44[local_0];
                        short point = local_1;
                        short local_37 = 0;
                        do
                        {
                            s_flight_path_step *entry = &arg_4->field_30[local_37];
                            path_initialize_world_step(entry, &record->field_4[point]);
                            ++local_37;
                            if (point == local_2) break;
                            point += local_2 > local_1 ? 1 : -1;
                        } while (local_37 < 4);
                        if (local_37 < 4)
                        {
                            path_initialize_world_step(&arg_4->field_30[local_37], &marker_position);
                            ++local_37;
                            arg_4->field_2c = true;
                        }
                        else arg_4->field_2c = false;
                        arg_4->field_2d = (byte)local_37;
                        local_4 = true;
                    }
                    else
                    {
                        local_4 = false;
                    }
                }
            }
        }
    }
    return local_4;
}

long object_get_root(long arg_0);
long character_general_settings_get(long arg_0);
bool path_align_animation_starts(long arg_0, long arg_1, long arg_2, long arg_3, long arg_4,
    point3f const *arg_5, vector3f const *arg_6, point3f *arg_7,
    long *arg_8, vector3f *arg_9, long *arg_10);
struct s_flight_point_list;
void path_collect_area_flight_points(s_flight_point_list *list, short block_index, short range_index);
bool path_is_flight_segment_clear(point3f const *arg_0, point3f const *arg_1, long arg_2, long arg_3);

struct s_actor_flight_request
{
    short field_0;
    byte field_2[0xa];
    s_reference field_c;
    bool field_10;
    byte field_11[0x18];
    bool field_29;
    byte field_2a[2];
    vector3f field_2c;
};
struct s_flight_path_actor_view { byte field_0[0x18]; long field_18; byte field_1c[0x38]; long field_54; };

// Plans a direct flight or waypoint detour and adjusts the approach for perching or landing.
// @retail 0x29e730
bool __stdcall path_build_flight_route(s_actor_flight_request *arg_0, long arg_1, point3f const *arg_2,
    s_path_node_position const *arg_3, s_reference arg_4, s_flight_reachability_cache *arg_5,
    long arg_6, s_flight_path_result *arg_7)
{
    bool local_0 = false;
    s_flight_path_actor_view *local_1 = (s_flight_path_actor_view *)(g_actors->data + (arg_1 & 0xffff) * 0x888);
    long local_2;
    if (local_1->field_18 != NONE)
        local_2 = object_get_root(local_1->field_18);
    else
        local_2 = NONE;
    memset(arg_7, 0, sizeof(*arg_7));
    s_path_node_position local_3;
    s_path_node_position local_6;
    if (arg_0->field_0 == 6)
    {
        vector3f local_4;
        vector3f local_8;
        point3f local_9;
        {
            point3f local_5;
            if (!firing_position_get_perch_target(arg_0->field_c, &local_5, &local_4)) goto local_20;
            if (!path_align_animation_starts(arg_1, 0xf000545, 0x5000049, 0x6000542, 0x400000c,
                &local_5, &local_4, &local_9, NULL, &local_8, NULL)) goto local_20;
        }
        s_firing_position_definition_view *local_10 = firing_position_resolve_reference(arg_0->field_c);
        vector3f local_11;
        if (!path_node_vector_from_world(((s_path_node_position *)local_10)->output_index, &local_8, &local_11)) goto local_20;
        if (!path_node_point_from_world(((s_path_node_position *)local_10)->output_index, &local_9, &local_3.point)) goto local_20;
        local_3.output_index = ((s_path_node_position *)local_10)->output_index;
        point3f local_24;
        local_24.x = local_9.x + local_4.i * 1.5f;
        local_24.y = local_9.y + local_4.j * 1.5f;
        local_24.z = local_9.z + local_4.k * 1.5f;
        if (arg_0->field_10)
        {
            arg_0->field_29 = true;
            arg_0->field_2c = local_8;
        }
        else if (path_node_point_from_world(((s_path_node_position *)local_10)->output_index, &local_24, &local_6.point))
        {
            local_6.output_index = local_3.output_index;
            local_0 = true;
        }
        goto local_21;
    }

    if (arg_0->field_0 == 4)
    {
        long local_12 = character_general_settings_get(local_1->field_54);
        if (!local_12 || (*(byte *)local_12 & 2)) goto local_20;
        s_firing_position_definition_view *local_10 = firing_position_resolve_reference(arg_0->field_c);
        if (!local_10 || !((byte)local_10->flags & 0x40)) goto local_20;
        vector3f local_4;
        point3f local_5;
        vector3f local_8;
        point3f local_9;
        if (!firing_position_get_landing_target(arg_0->field_c, &local_5, &local_8)) goto local_20;
        if (!path_align_animation_starts(arg_1, 0x6000542, 0x400069d, 0x6000542, 0x400000c,
            &local_5, &local_8, &local_9, NULL, &local_4, NULL)) goto local_20;
        if (!path_node_point_from_world(((s_path_node_position *)local_10)->output_index, &local_9, &local_3.point)) goto local_20;
        local_3.output_index = ((s_path_node_position *)local_10)->output_index;
        goto local_21;
    }
local_20:
    local_3 = *arg_3;
    local_0 = false;
local_21:
    point3f local_7;
    if (local_3.output_index != NONE)
    {
        if (!path_node_point_to_world(local_3.output_index, &local_3.point, &local_7))
            local_7 = local_3.point;
    }
    else
        local_7 = local_3.point;
    arg_7->field_1c = *arg_2;
    arg_7->field_4 = local_3;
    arg_7->field_28 = NONE;
    arg_7->field_14 = NONE;
    arg_7->field_2e = false;
    arg_7->field_18 = 0.0f;
    bool local_13;
    if (path_is_flight_segment_clear(arg_2, &local_7, local_2, arg_6))
    {
        arg_7->field_30[0].field_0 = NONE;
        arg_7->field_30[0].field_c = local_3;
        arg_7->field_30[0].field_4 = NONE;
        arg_7->field_30[0].field_8 = NONE;
        arg_7->field_2d = 1;
        arg_7->field_2c = true;
        local_13 = true;
    }
    else
    {
        if (REFERENCE_EQUAL(arg_4, g_firing_position_none) || (arg_4.unknown2 & 0x8000))
        {
            local_13 = false;
        }
        else
        {
            s_flight_reachability_cache local_15;
            if (!arg_5)
            {
                s_firing_position_definition_view *range_data = firing_position_resolve_reference(arg_4);
                arg_5 = &local_15;
                local_15.field_b4 = 0;
                path_collect_area_flight_points((s_flight_point_list *)&local_15, arg_4.unknown2, range_data->unknown10);
            }
            local_13 = path_find_firing_position_detour(arg_2, local_2, arg_4, arg_5, arg_7);
            if (local_13 && arg_7->field_2c && arg_7->field_2d > 0)
            {
                arg_7->field_30[arg_7->field_2d - 1].field_0 = NONE;
                arg_7->field_30[arg_7->field_2d - 1].field_c = local_3;
                arg_7->field_30[arg_7->field_2d - 1].field_4 = NONE;
                arg_7->field_30[arg_7->field_2d - 1].field_8 = NONE;
            }
        }
    }
    if (local_13 && arg_7->field_2c && local_0)
    {
        short local_18 = arg_7->field_2d - 1;
        if (arg_7->field_2d < 4)
        {
            arg_7->field_30[arg_7->field_2d] = arg_7->field_30[arg_7->field_2d - 1];
            ++arg_7->field_2d;
        }
        else arg_7->field_2c = false;
        s_flight_path_step *local_19 = &arg_7->field_30[local_18];
        local_19->field_0 = NONE;
        local_19->field_8 = NONE;
        local_19->field_c = local_6;
        local_19->field_4 = NONE;
        local_19->field_2 = 0;
    }
    arg_7->field_0 = local_13;
    if (!local_13)
    {
        short *local_23 = (short *)(g_actors->data + (arg_1 & 0xffff) * 0x888 + 0x5b4);
        if (++*local_23 > 32) *local_23 = 0;
    }
    return arg_7->field_0;
}
