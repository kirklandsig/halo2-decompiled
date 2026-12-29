// @flags /O2 /Gr
// Sets up the AI for a newly loaded section of the level (structure BSP).
// Reassigns actors, connects placed scenery and machines to the pathfinding data they own, lists the object
// nodes that path points move with and creates flocks for that section.

#include "base_definitions.h"
#include "actor_datum.h"
#include "slot_handler.h"
#include "globals.h"
#include "squads.h"
#include "ai_bsp_initialization.h"
#include "squad_management.h"
#include "actor_location_and_unit_state.h"
#include "actor_unit_management.h"
#include "actor_state_and_controls.h"
#include "pathfinding_object_owners.h"
#include "path_node_bindings.h"
#include "scenario_flocks.h"

// Starts a walk over the squad pool if the AI is active.
PRIVATE inline void squad_walk_begin(s_squad_pool_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->records.data = g_squads;
		iterator->records.index = NONE;
	}
}

/* Returns the next squad, or NULL at the end or while the AI is off. */
PRIVATE __forceinline s_squad_datum *ai_bsp_next_squad(s_squad_pool_iterator *iterator)
{
	s_squad_datum *result = NULL;
	if (g_ai_shared_state->active)
	{
		s_squad_datum *datum = (s_squad_datum *)data_iterator_next_calling(&iterator->records);
		if (datum)
			result = datum;
		iterator->squad_index = iterator->records.datum_index & k_record_pool_index_mask;
	}
	iterator->squad = result;
	return result;
}

// Binds squads to the new BSP, reassigns actors, rebuilds pathfinding bindings and creates flocks.
// A squad qualifies if a current member or an unassigned actor meant for that squad can activate here.
// An actor can activate if the root object of its unit, or of a creature in its swarm, is inside the structure
// and has not been removed from the world. This differs from being awake.
// A returning awake actor can wake its suspended squad and the other members.
// @retail 0x1c7bb0
void ai_reassign_squads_and_flocks()
{
	if (g_ai_shared_state->active)
	{
		// Only bound squads lose members that cannot activate here.
		short current_bsp_index = g_scenario_loaded_structure;
		s_squad_pool_iterator squad_walk;
		s_squad_datum *squad;
		squad_walk_begin(&squad_walk);
		while ((squad = ai_bsp_next_squad(&squad_walk)) != NULL)
		{
			long squad_index = squad_walk.squad_index;
			if (squad_can_activate(squad_index))
			{
				squad_get(squad_index)->bsp_index = (short)current_bsp_index;
				s_squad_actor_iterator actor_cursor;
				squad_actors_begin(&actor_cursor, squad_index);
				s_actor_datum *actor;
				while ((actor = squad_actors_next(&actor_cursor)) != NULL)
				{
					if (!actor_update_bsp_locations(actor_cursor.actor_index))
					{
						// The actor saves its squad in actor->intended_squad_index before
						// squad_remove_actor clears squad_index.
						// Byte addressing keeps the actor pointer live across the location check.
						*(long *)((byte *)actor + (long)offsetof(s_actor_datum, intended_squad_index)) =
							actor->squad_index;
						squad_remove_actor(actor_cursor.actor_index, false);
						actor_add_to_unassigned_list(actor_cursor.actor_index);
					}
				}
			}
			else
				squad_get(squad_index)->bsp_index = NONE;

			// Suspend active squads even when they have no place in this BSP.
			if (squad->signed_flags_low & k_squad_active_flag)
			{
				squad_get(squad_index)->suspension_delay_ticks = 0;
				squad_suspend_members(squad_index);
			}
		}

		// Save the next link before moving an actor to its intended squad.
		long next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
		while (next_actor_index != NONE)
		{
			s_actor_view *actor = actor_get(next_actor_index);
			long actor_index = next_actor_index;
			next_actor_index = actor->next_actor_index;
			if (actor_can_activate(actor_index) && actor_update_bsp_locations(actor_index))
			{
				long intended_squad_index = actor->intended_squad_index;
				if (intended_squad_index != NONE && squad_get(intended_squad_index)->bsp_index == (short)current_bsp_index)
				{
					actor_remove_from_unassigned_list(actor_index);
					squad_add_actor(actor_index, (short)actor->intended_squad_index, true);
				}
			}

			// Sleep even newly reassigned actors, preserving existing sleep times.
			actor = actor_get(actor_index);
			if (actor->is_awake)
			{
				actor->is_awake = false;
				actor->deactivation_time = g_game_time_globals->game_time;
				--g_ai_shared_state->awake_actor_count;
			}
		}

		// With membership settled, attach the paths and flocks to the new BSP.
		path_bind_objects_to_bsp(current_bsp_index);
		path_rebuild_node_bindings();
		flock_create_for_current_bsp();
	}
}
