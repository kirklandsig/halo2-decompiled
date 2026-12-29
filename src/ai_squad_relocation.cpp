// @flags /O2 /Gr /arch:SSE
/* A script command moves units whose actors cannot activate to squad starting locations.
   An actor cannot activate while its unit's root (the outermost parent, or the unit itself) is removed
   from the world or outside the level structure.
   The command includes unassigned actors waiting to join a selected squad. */

#include "squads.h"
#include "actor_datum.h"
#include "object_datum.h"
#include "object_kinds.h"
#include "scenario_squads.h"
#include "ai_script_commands.h"
#include "path_point_positions.h"
#include "ai_object_iterators.h"
#include "globals.h"

#include "ai_squad_relocation.h"
#include "actor_state_and_controls.h"
#include "actor_location_and_unit_state.h"
#include "actor_unit_management.h"
#include "squad_management.h"
#include "path_node_bindings.h"
#include "squad_initialization.h"
#include "unit_object_type.h"
#include "object_attachment.h"
#include "object_transforms.h"

enum
{
	k_start_word_shift = 5,
	k_start_bit_mask = 31,
	k_start_mask_words = 1,
	k_start_search_passes = 2
};

#define k_initial_start_distance_squared 3.402823466e38f

__forceinline real point3d_distance_squared(point3f const *from, point3f const *to)
{
	real dx = from->x - to->x;
	real dy = from->y - to->y;
	real dz = from->z - to->z;
	return dz * dz + dy * dy + dx * dx;
}

/* A squad start can move with an object node, such as a lift's platform.
   Convert the start to world coordinates. If it has no binding or the node is
   unavailable, use the stored coordinates, just as in the distance test below.
   The original inlines path_point_get_world_position here. */
__forceinline void squad_start_get_world_position(s_path_node_position const *start_position, point3f *world_position)
{
	if (start_position->binding_index != NONE)
	{
		if (!path_node_point_to_world(start_position->binding_index, &start_position->point, world_position))
			*world_position = start_position->point;
	}
	else
	{
		*world_position = start_position->point;
	}
}

// Move units whose actors cannot activate to the nearest unused start in their squad.
// Include members of the selected squads and unassigned actors waiting to join them.
// Reuse starts once all are taken. Actors that can activate after the move rejoin or stay
// in the squad. While AI is active, the others wait on the unassigned list.
// @retail 0x275380
void ai_relocate_disabled_units(long ai_index)
{
	if (ai_index_get_type(ai_index) == _ai_index_type_squad || ai_index_get_type(ai_index) == _ai_index_type_squad_group)
	{
		// Visit the requested squad or all squads in the group.
		s_ai_squad_iterator squad_walk_state;
		ai_squad_iterator_new_inline(&squad_walk_state, ai_index);
		while (ai_squad_iterator_next(&squad_walk_state))
		{
			s_squad_placement_definition *squad = &g_scenario->squads[squad_walk_state.squad_index & k_ai_index_value_mask];
			if (squad->count > 0)
			{
				long candidate_count = 0;
				short moved_count = 0;
				dword used_starts[k_start_mask_words] = { 0 };
				long candidates[k_maximum_actors];

				// Collect both lists before moving anyone. A move can change squad membership.
				// A unit cannot activate if its root is removed from the world or outside the structure.
				s_squad_actor_iterator member_iterator;
				squad_actors_begin(&member_iterator, squad_walk_state.squad_index);
				// Both candidate walks and the move use s_actor_view to match the original's code.
				s_actor_view *candidate_actor;
				while ((candidate_actor = (s_actor_view *)squad_actors_next(&member_iterator)) != NULL)
				{
					long candidate_index = member_iterator.actor_index;
					if (!actor_can_activate(candidate_index) && candidate_actor->unit_index != NONE)
						candidates[candidate_count++] = candidate_index;
				}

				// A script can change intended_squad_index while the actor is unassigned.
				long unassigned_actor_index = g_ai_shared_state->first_unassigned_actor_index;
				while (unassigned_actor_index != NONE)
				{
					long candidate_index = unassigned_actor_index;
					s_actor_view *candidate_actor = (s_actor_view *)actor_datum_get(candidate_index);
					if (!actor_can_activate(candidate_index) && candidate_actor->unit_index != NONE &&
						candidate_actor->intended_squad_index == squad_walk_state.squad_index)
						candidates[candidate_count++] = candidate_index;
					unassigned_actor_index = candidate_actor->next_actor_index;
				}

				// Each unit gets the nearest unused start, measured in world space.
				for (short candidate = 0; candidate < candidate_count; candidate++)
				{
					long actor_index = candidates[candidate];
					s_actor_view *actor = (s_actor_view *)actor_datum_get(actor_index);
					short pass = 0;
					short start_index;
					do
					{
						real nearest_distance_squared = k_initial_start_distance_squared;
						start_index = NONE;
						for (short start_candidate = 0; start_candidate < squad->count; start_candidate++)
						{
							if (!(used_starts[start_candidate >> (long)k_start_word_shift] &
								(1UL << (start_candidate & (long)k_start_bit_mask))))
							{
								s_path_node_position const *start = &squad->entries[start_candidate].position;
								real distance_squared;
								if (start->binding_index == NONE)
								{
									distance_squared = point3d_distance_squared(&actor->position, &start->point);
								}
								else
								{
									point3f start_position;
									if (!path_node_point_to_world(start->binding_index, &start->point, &start_position))
										start_position = start->point;
									distance_squared = point3d_distance_squared(&actor->position, &start_position);
								}
								if (nearest_distance_squared > distance_squared)
								{
									nearest_distance_squared = distance_squared;
									start_index = start_candidate;
								}
							}
						}
						if (start_index != NONE)
							break;

						// If all starts are taken, retry this unit with every start available.
						used_starts[0] = 0;
						pass++;
					}
					while (pass < k_start_search_passes);
					if (start_index != NONE)
					{
						point3f nearest_start;
						squad_start_get_world_position(&squad->entries[start_index].position, &nearest_start);

						// The controller view omits the parent link in the common object record.
						// The unit must leave its parent before it can move independently.
						s_object_common_datum *unit = (s_object_common_datum *)object_controller_view_get(actor->unit_index);
						if (unit->parent_index != NONE)
						{
							if ((1UL << unit->object_type) & k_object_unit_mask)
								unit_push_off_parent(actor->unit_index);
							else
								object_detach_from_parent(actor->unit_index);
						}
						object_set_position_and_axes(actor->unit_index, &nearest_start, NULL, NULL, NULL, false);
						used_starts[start_index >> (long)k_start_word_shift] |= 1UL << (start_index & (long)k_start_bit_mask);
						moved_count++;
						// The update returns whether the actor can activate at the new location.
						if (actor_update_bsp_locations(actor_index))
						{
							if (actor->intended_squad_index == squad_walk_state.squad_index)
							{
								actor_remove_from_unassigned_list(actor_index);
								squad_add_actor(actor_index, (short)squad_walk_state.squad_index, true);
							}
						}
						else if (actor->squad_index == squad_walk_state.squad_index)
						{
							actor->intended_squad_index = squad_walk_state.squad_index;
							squad_remove_actor(actor_index, false);
							if (g_ai_shared_state->active)
							{
								// This is the same record as actor, looked up again.
								s_actor_view *unassigned_actor = (s_actor_view *)actor_datum_get(actor_index);
								unassigned_actor->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
								g_ai_shared_state->first_unassigned_actor_index = actor_index;
								unassigned_actor->is_unassigned = true;
								unassigned_actor->last_active_cluster_time = g_game_time_globals->game_time;
								actor_release_position_claims(actor_index, false);
							}
						}
					}
				}

				if (moved_count > 0)
					squad_initialize_orders_and_activity(squad_walk_state.squad_index);
			}
		}
	}
}
