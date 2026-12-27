// @flags /O2 /arch:SSE /Gr
// Creates one member of a squad where the scenario places it, or at a marker on the vehicle that lets it out.

#include "scenario_squads.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_markers.h"
#include "vector_magnitudes.h"
#include "squad_actor_placement.h"
#include "quaternion_and_segment_math.h"
#include "object_memory_and_update.h"
#include "actor_lifecycle.h"
#include "squads.h"
#include "tag_links.h"

// String ID of the marker on a vehicle at which the squad's actors appear.
enum { k_vehicle_actor_spawn_marker = 0x700061d };

// Creates an actor from a squad's starting location and returns its index, or NONE.
// The location can override the squad's character. If vehicle_index names a vehicle with a spawn marker, the
// marker replaces the starting position and facing. The actor keeps the name of the location.
// @retail 0x203780
long squad_spawn_actor_at_location(long vehicle_index, short location_index, short squad_index, bool collect_garbage)
{
	long result = NONE;
	if (location_index != NONE)
	{
		s_squad_placement_definition *squad_definition = &g_scenario->squads[(word)squad_index];
		s_squad_starting_location *location = &squad_definition->entries[location_index];
		word location_character_type = location->character_type_index;
		short character_type;
		if ((short)location_character_type != NONE)
			character_type = (short)location_character_type;
		else
			character_type = squad_definition->character_type_index;
		if (character_type >= 0 && character_type < g_scenario->character_count)
		{
			s_tag_reference *character_entry = &g_scenario->character_references[character_type];
			if (character_entry->tag_index != NONE)
			{
				s_squad_starting_location vehicle_location;
				s_squad_starting_location const *placement;
				s_object_marker marker;
				if (vehicle_index != NONE && object_find_markers(vehicle_index, k_vehicle_actor_spawn_marker, &marker, 1, false) > 0)
				{
					vehicle_location = *location;
					vehicle_location.position.point = marker.matrix.position;
					// The marker is already in world space. Drop the starting location's node binding.
					vehicle_location.position.binding_index = NONE;
					vector3f_get_yaw_and_pitch(&vehicle_location.facing, &marker.matrix.forward);
					placement = &vehicle_location;
				}
				else
					placement = location;
				if (collect_garbage)
					objects_collect_garbage();
				// The last argument lets the squad's substitution settings replace the character.
				long actor_index = actor_create_from_placement(character_entry->tag_index, squad_index, placement, true);
				if (actor_index != NONE)
				{
					actor_datum_get(actor_index)->starting_location_name = location->location_name;
					result = actor_index;
				}
			}
		}
	}
	return result;
}
