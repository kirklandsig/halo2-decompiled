#include "base_definitions.h"
#include "globals.h"
#include "object_markers.h"
#include "vector_magnitudes.h"

// @flags /O2 /arch:SSE /Gr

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

vector2f *vector3f_get_yaw_and_pitch(vector2f *arg_0, vector3f const *arg_1);
void objects_collect_garbage(void);
long __stdcall actor_create_from_placement(long arg_0, long arg_1, s_squad_starting_location const *arg_2, bool arg_3);

// Spawns the selected character at the starting location or at a marker and stores the location name.
// @retail 0x203780
long squad_spawn_actor_at_location(long arg_0, short arg_1, short arg_2, bool arg_3)
{
    long local_0 = NONE;
    if (arg_1 != NONE)
    {
        byte *local_3 = *(byte **)((byte *)g_scenario + 0x164) + (word)arg_2 * 0x74;
        s_squad_starting_location *local_4 = (s_squad_starting_location *)(*(byte **)(local_3 + 0x4c) + arg_1 * 0x64);
        word local_5 = local_4->character_type_index;
        short local_10;
        if ((short)local_5 != NONE)
            local_10 = (short)local_5;
        else
            local_10 = *(short *)(local_3 + 0x36);
        if (local_10 >= 0 && local_10 < *(long *)((byte *)g_scenario + 0x178))
        {
            long *local_6 = (long *)(*(byte **)((byte *)g_scenario + 0x17c) + local_10 * 8);
            if (local_6[1] != NONE)
            {
                s_squad_starting_location local_7;
                s_squad_starting_location const *local_8;
                s_object_marker local_9;
                if (arg_0 != NONE && object_find_markers(arg_0, 0x700061d, &local_9, 1, false) > 0)
                {
                    local_7 = *local_4;
                    local_7.position = local_9.matrix.position;
                    local_7.output_index = NONE;
                    vector3f_get_yaw_and_pitch(&local_7.facing, &local_9.matrix.forward);
                    local_8 = &local_7;
                }
                else
                    local_8 = local_4;
                if (arg_3)
                    objects_collect_garbage();
                long actor_index = actor_create_from_placement(local_6[1], arg_2, local_8, true);
                if (actor_index != NONE)
                {
                    *(long *)(g_actors->data + (actor_index & 0xffff) * 0x888 + 0x38) = local_4->location_name;
                    local_0 = actor_index;
                }
            }
        }
    }
    return local_0;
}
