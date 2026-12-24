// @flags /O2 /Gr /arch:SSE
/* The relocation script moves units whose actors cannot activate back to squad starting locations.
   It also handles actors waiting to rejoin their squad. */

#include "squads.h"
#include "ai_script_commands.h"
#include "path_point_positions.h"
#include "ai_object_iterators.h"
#include "globals.h"

struct s_location;
bool actor_can_activate(long actor_index);
bool actor_update_bsp_locations(long actor_index);
void actor_release_position_claims(long actor_index, bool conditional);
void actor_remove_from_unassigned_list(long actor_index);
void squad_add_actor(long actor_index, short squad_index, bool keep_team);
void squad_remove_actor(long actor_index, bool keep_count);
void squad_initialize_orders_and_activity(long squad_index);
void unit_push_off_parent(long unit_index);
void object_detach_from_parent(long object_index);
void object_wake_with_parents(long object_index);
void __stdcall object_request_deletion(long object_index);
bool simulation_object_is_client_copy(long object_index);
void object_dispatch_moved(long object_index, long position, long forward, long up);
bool __stdcall object_set_placement(long object_index, point3f const *position, vector3f const *forward, vector3f const *up,
    s_location const *location, bool update, bool physics, bool force, bool keep_partition);

/* An unassigned actor waits to rejoin the squad named by source_squad_index. */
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

__forceinline real point3d_distance_squared(point3f const *from, point3f const *to)
{
    real dx = from->x - to->x;
    real dy = from->y - to->y;
    real dz = from->z - to->z;
    return dz*dz + dy*dy + dx*dx;
}

/* The original inlines path_point_get_world_position here. */
__forceinline void squad_start_get_world_position(s_path_node_position const *start_position, point3f *world_position)
{
    if (start_position->output_index != NONE)
    {
        if (!path_node_point_to_world(start_position->output_index, &start_position->point, world_position))
            *world_position = start_position->point;
    }
    else
    {
        *world_position = start_position->point;
    }
}

void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);

// Each unit moves to the nearest unused start in its squad. Once all starts are taken, they can
// be used again. Actors that can activate after the move rejoin or stay in the squad.
// The others wait on the unassigned list.
// @retail 0x275380
void ai_relocate_disabled_units(long ai_index)
{
    if (ai_index_get_type(ai_index) == _ai_index_type_squad || ai_index_get_type(ai_index) == _ai_index_type_squad_group)
    {
        s_ai_squad_iterator squad_iterator;
        ai_squad_iterator_new_inline(&squad_iterator, ai_index);
        while (ai_squad_iterator_next(&squad_iterator))
        {
            s_squad_starting_location_table *start_table = &((s_scenario_relocation_view *)g_scenario)->squads[squad_iterator.squad_index & 0xffff];
            if (start_table->starting_location_count > 0)
            {
                long candidate_count = 0;
                short moved_count = 0;
                dword used_starts[1] = { 0 };
                long candidates[256];
                s_squad_actor_iterator member_iterator;
                squad_actors_begin(&member_iterator, squad_iterator.squad_index);
                s_actor_relocation_view *candidate_actor;
                while ((candidate_actor = (s_actor_relocation_view *)squad_actors_next(&member_iterator)) != NULL)
                {
                    long candidate_index = member_iterator.actor_index;
                    if (!actor_can_activate(candidate_index) && candidate_actor->unit_index != NONE)
                        candidates[candidate_count++] = candidate_index;
                }
                long unassigned_actor_index = g_ai_shared_state->first_unassigned_actor_index;
                while (unassigned_actor_index != NONE)
                {
                    long candidate_index = unassigned_actor_index;
                    s_actor_relocation_view *candidate_actor = (s_actor_relocation_view *)actor_datum_get(candidate_index);
                    if (!actor_can_activate(candidate_index) && candidate_actor->unit_index != NONE && candidate_actor->source_squad_index == squad_iterator.squad_index)
                        candidates[candidate_count++] = candidate_index;
                    unassigned_actor_index = candidate_actor->next_actor_index;
                }
                /* Here candidate_index indexes the list, whereas the searches use actor indices. */
                for (short candidate_index = 0; candidate_index < candidate_count; candidate_index++)
                {
                    long candidate_actor = candidates[candidate_index];
                    s_actor_relocation_view *actor = (s_actor_relocation_view *)actor_datum_get(candidate_actor);
                    short pass = 0;
                    short start_index;
                    do
                    {
                        /* The search uses the squared distance. The move uses the point itself. */
                        real nearest_start = 3.402823466e38f;
                        start_index = NONE;
                        /* During the search, relocation_target indexes the squad's starting locations. */
                        for (short relocation_target = 0; relocation_target < start_table->starting_location_count; relocation_target++)
                        {
                            if (!(used_starts[relocation_target >> 5] & (1UL << (relocation_target & 31))))
                            {
                                s_path_node_position const *start = &start_table->starting_locations[relocation_target].position;
                                real distance_squared;
                                if (start->output_index == NONE)
                                {
                                    distance_squared = point3d_distance_squared(&actor->position, &start->point);
                                }
                                else
                                {
                                    point3f start_position;
                                    if (!path_node_point_to_world(start->output_index, &start->point, &start_position))
                                        start_position = start->point;
                                    distance_squared = point3d_distance_squared(&actor->position, &start_position);
                                }
                                if (nearest_start > distance_squared)
                                {
                                    nearest_start = distance_squared;
                                    start_index = relocation_target;
                                }
                            }
                        }
                        if (start_index != NONE) break;
                        used_starts[0] = 0;
                        pass++;
                    } while (pass < 2);
                    if (start_index != NONE)
                    {
                        point3f nearest_start;
                        squad_start_get_world_position(&start_table->starting_locations[start_index].position,&nearest_start);
                        /* The unit must leave its parent before it can move independently. */
                        s_handler_object_view *relocation_target = handler_object_get(actor->unit_index);
                        if (*(long *)((byte *)relocation_target + 0x14) != NONE)
                        {
                            if ((1UL << relocation_target->type) & 3) unit_push_off_parent(actor->unit_index);
                            else object_detach_from_parent(actor->unit_index);
                        }
                        object_set_position_and_axes(actor->unit_index, &nearest_start, NULL, NULL, NULL, false);
                        used_starts[start_index >> 5] |= 1UL << (start_index & 31);
                        moved_count++;
                        if (actor_update_bsp_locations(candidate_actor))
                        {
                            if (actor->source_squad_index == squad_iterator.squad_index)
                            {
                                actor_remove_from_unassigned_list(candidate_actor);
                                squad_add_actor(candidate_actor,(short)squad_iterator.squad_index,true);
                            }
                        }
                        else if (actor->squad_index == squad_iterator.squad_index)
                        {
                            actor->source_squad_index = squad_iterator.squad_index;
                            squad_remove_actor(candidate_actor,false);
                            if (g_ai_shared_state->active)
                            {
                                s_actor_relocation_view *unassigned_actor = (s_actor_relocation_view *)actor_datum_get(candidate_actor);
                                unassigned_actor->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
                                g_ai_shared_state->first_unassigned_actor_index = candidate_actor;
                                unassigned_actor->is_unassigned = true;
                                unassigned_actor->last_active_cluster_time = g_game_time_globals->game_time;
                                actor_release_position_claims(candidate_actor,false);
                            }
                        }
                    }
                }
                if (moved_count > 0) squad_initialize_orders_and_activity(squad_iterator.squad_index);
            }
        }
    }
}
