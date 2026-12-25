// @flags /O2 /arch:SSE /Gr
// Creates one actor of a squad at one of the squad's starting locations or at a vehicle.

#include "scenario_squads.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_markers.h"
#include "vector_magnitudes.h"
#include "squad_actor_placement.h"
#include "quaternion_and_segment_math.h"
#include "object_memory_and_update.h"
#include "actor_lifecycle.h"

// Creates the actor of a starting location and returns it, or NONE. When vehicle_index names an object with
// the marker 0x700061d, the actor starts at that marker and faces along it. The character is the location's
// own or else the squad's, and the squad may still replace it. The actor remembers the name of the location.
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
            long *character_entry = (long *)(g_scenario->characters + character_type * 8);
            if (character_entry[1] != NONE)
            {
                s_squad_starting_location vehicle_location;
                s_squad_starting_location const *placement;
                s_object_marker marker;
                if (vehicle_index != NONE && object_find_markers(vehicle_index, 0x700061d, &marker, 1, false) > 0)
                {
                    vehicle_location = *location;
                    vehicle_location.position.point = marker.matrix.position;
                    vehicle_location.position.output_index = NONE;
                    vector3f_get_yaw_and_pitch(&vehicle_location.facing, &marker.matrix.forward);
                    placement = &vehicle_location;
                }
                else
                    placement = location;
                if (collect_garbage)
                    objects_collect_garbage();
                long actor_index = actor_create_from_placement(character_entry[1], squad_index, placement, true);
                if (actor_index != NONE)
                {
                    *(long *)(g_actors->data + (actor_index & 0xffff) * 0x888 + 0x38) = location->location_name;
                    result = actor_index;
                }
            }
        }
    }
    return result;
}
