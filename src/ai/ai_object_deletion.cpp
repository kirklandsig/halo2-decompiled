// @flags /O2 /Gr
// Removes AI references to deleted objects while the AI is active.
#include "object_kinds.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor_traversal.h"
#include "globals.h"
#include "ai_object_deletion.h"
#include "ai_clumps.h"
#include "simulation_objects.h"
#include "actor_unit_management.h"
#include "squad_management.h"
#include "creature_controller_events.h"
#include "vocalization_queue.h"
#include "path_machine_removal.h"
#include "dynamic_firing_points.h"
#include "swarm.h"
#include "ai.h"
#include "unit_record.h"
#include "props.h"

// A clump (a group of nearby teammates) sets this when it creates a prop (its shared record of a known
// object) for the object. The flag stays when the prop goes.
enum { k_object_had_prop_flag = 2 };

// A list of units with room for eight. The count and list lie inside s_ai_globals::unit_list_storage.
// Map startup clears the count. No other code in src/ names the list, so its purpose is unknown.
struct s_ai_unit_list
{
	byte unknown000[0x342];
	short unit_count;
	long unit_indices[1]; // The count gives the length of this trailing list.
};

// Clears AI references to a deleted object while the AI is active. Units, creatures and objects that
// have had a prop need clump and dialogue cleanup. Deleting a unit also frees its actor.
// @retail 0x1c9f30
void __stdcall ai_on_object_deleted(long object_index)
{
	if (g_ai_shared_state->active)
	{
		s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
		short type = object->signed_object_type;
		long type_bit = 1 << type;
		if ((type_bit & (k_object_unit_mask | k_object_creature_flag)) || (object->ai_flags & k_object_had_prop_flag))
		{
			clump_on_object_deleted(object_index);
			if (type_bit & k_object_unit_mask)
			{
				s_unit_record *unit = (s_unit_record *)object_get(object_index);
				if (unit->actor_slot_index != NONE)
					simulation_unit_release_actor_slot(object_index);
				if (unit->actor_index != NONE)
					actor_release_and_unlink(unit->actor_index, false);
				if (unit->signed_object_type == _object_kind_vehicle && ((s_vehicle_record *)unit)->squad_index != NONE)
					squad_unlink_vehicle_member(((s_vehicle_record *)unit)->squad_index, object_index);

				// Clear any remaining vehicle indices that name this unit and the associated gunner and collision
				// hazard flags.
				// For a deleted vehicle, clump_on_object_deleted already clears matching vehicle indices,
				// so those tracking records skip this test and keep their flags.
				s_data_datum_iterator trackings;
				trackings.data = g_prop_trackings;
				trackings.index = NONE;
				trackings.datum_index = NONE;
				while (data_datum_iterator_next(&trackings))
				{
					s_prop_tracking *tracking = (s_prop_tracking *)trackings.datum;
					if (tracking->observation.vehicle_index == object_index)
					{
						tracking->observation.vehicle_index = NONE;
						tracking->observation.drives_collision_hazard = false;
						tracking->observation.is_vehicle_gunner = false;
					}
				}

				// Fill a gap with the last unit in the list.
				s_ai_unit_list *unit_list = (s_ai_unit_list *)g_ai_shared_state;
				for (short index = 0; index < unit_list->unit_count; ++index)
				{
					long *listed_unit = &unit_list->unit_indices[index];
					if (*listed_unit == object_index)
					{
						--unit_list->unit_count;
						if (unit_list->unit_count > 0)
							*listed_unit = unit_list->unit_indices[unit_list->unit_count];
					}
				}
				squad_on_object_deleted(object_index);
			}
			else if (type == _object_kind_creature)
				creature_controller_on_object_deleted(object_index);
			vocalization_on_object_deleted(object_index);
		}

		// Clear machine path node bindings and dynamic firing point owner references.
		if (type_bit & k_object_units_scenery_machines_crates_mask)
		{
			path_on_machine_deleted(object_index);
			dynamic_firing_points_on_object_deleted(object_index);
		}

		// Only projectiles without the prop flag skip actor and swarm notifications.
		if (type != _object_kind_projectile || (object->ai_flags & k_object_had_prop_flag))
		{
			s_actor_iterator actors;
			actor_iterator_initialize(&actors, false);
			while (actor_iterator_advance(&actors))
				actor_on_object_deleted(actors.actor_index, object_index);
			swarm_spawn_slots_clear_object(object_index);
		}

		// Every deletion clears any matching player seat reservation.
		ai_players_unit_deleted(object_index);
	}
}
