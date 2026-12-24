// @flags /O2 /arch:SSE /Gr
// Creates one actor of a squad at one of the squad's starting locations or at a vehicle.

#include "base_definitions.h"
#include "globals.h"
#include "object_markers.h"
#include "vector_magnitudes.h"

// A starting location of a squad in the scenario. character_type_index is an entry of the scenario's list of
// characters, or NONE for the squad's own.
struct s_squad_starting_location
{
    long location_name;
    point3f position;
    short output_index;
    byte field_12[2];
    vector2f facing;
    byte field_1c[4];
    short character_type_index;
    byte field_22[0x64 - 0x22];
};

vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *vector);
void objects_collect_garbage(void);
long __stdcall actor_create_from_placement(long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute);

// Creates the actor of a starting location and returns it, or NONE. When vehicle_index names an object with
// the marker 0x700061d, the actor starts at that marker and faces along it. The character is the location's
// own or else the squad's, and the squad may still replace it. The actor remembers the name of the location.
// @retail 0x203780
long squad_spawn_actor_at_location(long vehicle_index, short location_index, short squad_index, bool collect_garbage)
{
    long result = NONE;
    if (location_index != NONE)
    {
        byte *squad_definition = *(byte **)((byte *)g_scenario + 0x164) + (word)squad_index * 0x74;
        s_squad_starting_location *location = (s_squad_starting_location *)(*(byte **)(squad_definition + 0x4c) + location_index * 0x64);
        word location_character_type = location->character_type_index;
        short character_type;
        if ((short)location_character_type != NONE)
            character_type = (short)location_character_type;
        else
            character_type = *(short *)(squad_definition + 0x36);
        if (character_type >= 0 && character_type < *(long *)((byte *)g_scenario + 0x178))
        {
            long *character_entry = (long *)(*(byte **)((byte *)g_scenario + 0x17c) + character_type * 8);
            if (character_entry[1] != NONE)
            {
                s_squad_starting_location vehicle_location;
                s_squad_starting_location const *placement;
                s_object_marker marker;
                if (vehicle_index != NONE && object_find_markers(vehicle_index, 0x700061d, &marker, 1, false) > 0)
                {
                    vehicle_location = *location;
                    vehicle_location.position = marker.matrix.position;
                    vehicle_location.output_index = NONE;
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
