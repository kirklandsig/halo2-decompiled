// @flags /O2 /Gr /arch:SSE
#include "squads.h"
#include "ai_script_commands.h"
#include "path_point_positions.h"
#include "ai_object_iterators.h"
#include "globals.h"

struct s_location;
bool actor_can_activate(long arg_0);
bool actor_update_bsp_locations(long arg_0);
void actor_release_position_claims(long arg_0, bool arg_1);
void actor_remove_from_unassigned_list(long arg_0);
void squad_add_actor(long arg_0, short arg_1, bool arg_2);
void squad_remove_actor(long arg_0, bool arg_1);
void squad_initialize_orders_and_activity(long arg_0);
void unit_push_off_parent(long arg_0);
void object_detach_from_parent(long arg_0);
void object_wake_with_parents(long arg_0);
void __stdcall object_request_deletion(long arg_0);
bool simulation_object_is_client_copy(long object_index);
void object_dispatch_moved(long arg_0, long arg_1, long arg_2, long arg_3);
bool __stdcall object_set_placement(long arg_0, point3f const *arg_1, vector3f const *arg_2, vector3f const *arg_3,
    s_location const *arg_4, bool arg_5, bool arg_6, bool arg_7, bool arg_8);

struct s_actor_relocation_view
{
    byte field_0[0xa];
    bool is_unassigned;
    byte field_b[9];
    long last_active_cluster_time;
    long unit_index;
    byte field_1c[4];
    long next_actor_index;
    byte field_24[0xc];
    long squad_index;
    long source_squad_index;
    byte field_38[0x238-0x38];
    point3f position;
    byte field_244[0x888-0x244];
};
struct s_squad_start_point
{
    byte field_0[4];
    s_path_node_position position;
    byte field_14[0x64-0x14];
};
struct s_squad_starting_location_table
{
    byte field_0[0x48];
    long starting_location_count;
    s_squad_start_point *starting_locations;
    byte field_50[0x74-0x50];
};
struct s_scenario_relocation_view { byte field_0[0x164]; s_squad_starting_location_table *squads; };

/* the squared distance between two points */
__forceinline real point3d_distance_squared(point3f const *arg_0, point3f const *arg_1)
{
    real local_0 = arg_0->x - arg_1->x;
    real local_1 = arg_0->y - arg_1->y;
    real local_2 = arg_0->z - arg_1->z;
    return local_2*local_2 + local_1*local_1 + local_0*local_0;
}
/* the point copy path_point_get_world_position makes, which retail inlines at this call site */
__forceinline void squad_start_get_world_position(s_path_node_position const *arg_0, point3f *arg_1)
{
    if (arg_0->output_index != NONE)
    {
        if (!path_node_point_to_world(arg_0->output_index, &arg_0->point, arg_1))
            *arg_1 = arg_0->point;
    }
    else
    {
        *arg_1 = arg_0->point;
    }
}


void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);

// matches: the point copy keeps path_point_get_world_position's two-store shape, with the point's
// own copy in the else branch, the way retail inlines that helper here.
// @retail 0x275380
void ai_relocate_disabled_units(long arg_0)
{
    if (ai_index_get_type(arg_0) == _ai_index_type_squad || ai_index_get_type(arg_0) == _ai_index_type_squad_group)
    {
        s_ai_squad_iterator local_0;
        ai_squad_iterator_new_inline(&local_0, arg_0);
        while (ai_squad_iterator_next(&local_0))
        {
            s_squad_starting_location_table *local_1 = &((s_scenario_relocation_view *)g_scenario)->squads[local_0.squad_index & 0xffff];
            if (local_1->starting_location_count > 0)
            {
                long local_2 = 0;
                short local_3 = 0;
                dword local_4[1] = { 0 };
                long local_5[256];
                s_squad_actor_iterator local_20;
                squad_actors_begin(&local_20, local_0.squad_index);
                s_actor_relocation_view *local_8;
                while ((local_8 = (s_actor_relocation_view *)squad_actors_next(&local_20)) != NULL)
                {
                    long local_7 = local_20.actor_index;
                    if (!actor_can_activate(local_7) && local_8->unit_index != NONE)
                        local_5[local_2++] = local_7;
                }
                long local_6 = g_ai_shared_state->first_unassigned_actor_index;
                while (local_6 != NONE)
                {
                    long local_7 = local_6;
                    s_actor_relocation_view *local_8 = (s_actor_relocation_view *)actor_datum_get(local_7);
                    if (!actor_can_activate(local_7) && local_8->unit_index != NONE && local_8->source_squad_index == local_0.squad_index)
                        local_5[local_2++] = local_7;
                    local_6 = local_8->next_actor_index;
                }
                for (short local_7 = 0; local_7 < local_2; local_7++)
                {
                    long local_8 = local_5[local_7];
                    s_actor_relocation_view *local_9 = (s_actor_relocation_view *)actor_datum_get(local_8);
                    short local_10 = 0;
                    short local_11;
                    do
                    {
                        real local_12 = 3.402823466e38f;
                        local_11 = NONE;
                        for (short local_13 = 0; local_13 < local_1->starting_location_count; local_13++)
                        {
                            if (!(local_4[local_13 >> 5] & (1UL << (local_13 & 31))))
                            {
                                s_path_node_position const *local_14 = &local_1->starting_locations[local_13].position;
                                real local_19;
                                if (local_14->output_index == NONE)
                                {
                                    local_19 = point3d_distance_squared(&local_9->position, &local_14->point);
                                }
                                else
                                {
                                    point3f local_15;
                                    if (!path_node_point_to_world(local_14->output_index, &local_14->point, &local_15))
                                        local_15 = local_14->point;
                                    local_19 = point3d_distance_squared(&local_9->position, &local_15);
                                }
                                if (local_12 > local_19)
                                {
                                    local_12 = local_19;
                                    local_11 = local_13;
                                }
                            }
                        }
                        if (local_11 != NONE) break;
                        local_4[0] = 0;
                        local_10++;
                    } while (local_10 < 2);
                    if (local_11 != NONE)
                    {
                        point3f local_12;
                        squad_start_get_world_position(&local_1->starting_locations[local_11].position,&local_12);
                        s_handler_object_view *local_13 = handler_object_get(local_9->unit_index);
                        if (*(long *)((byte *)local_13 + 0x14) != NONE)
                        {
                            if ((1UL << local_13->type) & 3) unit_push_off_parent(local_9->unit_index);
                            else object_detach_from_parent(local_9->unit_index);
                        }
                        object_set_position_and_axes(local_9->unit_index, &local_12, NULL, NULL, NULL, false);
                        local_4[local_11 >> 5] |= 1UL << (local_11 & 31);
                        local_3++;
                        if (actor_update_bsp_locations(local_8))
                        {
                            if (local_9->source_squad_index == local_0.squad_index)
                            {
                                actor_remove_from_unassigned_list(local_8);
                                squad_add_actor(local_8,(short)local_0.squad_index,true);
                            }
                        }
                        else if (local_9->squad_index == local_0.squad_index)
                        {
                            local_9->source_squad_index = local_0.squad_index;
                            squad_remove_actor(local_8,false);
                            if (g_ai_shared_state->active)
                            {
                                s_actor_relocation_view *local_16 = (s_actor_relocation_view *)actor_datum_get(local_8);
                                local_16->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
                                g_ai_shared_state->first_unassigned_actor_index = local_8;
                                local_16->is_unassigned = true;
                                local_16->last_active_cluster_time = g_game_time_globals->game_time;
                                actor_release_position_claims(local_8,false);
                            }
                        }
                    }
                }
                if (local_3 > 0) squad_initialize_orders_and_activity(local_0.squad_index);
            }
        }
    }
}
