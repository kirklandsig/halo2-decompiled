// @flags /O2 /arch:SSE /Gr
/* The network event that shows the effect of a flag at a position when it is captured or reset. This file
   holds the part that plays it on the receiving machine; simulation_event_send_weapon_effect sends it. */

#include "effects.h"
#include "globals.h"
#include "simulation_objects.h"
#include "object_types_21_2.h"
#include <string.h>

extern vector3f *g_real_math_down3d;
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);

// Plays the event. data holds the kind of effect (0 or 1, one of two effects of the multiplayer globals) and
// the position. The effect gets five markers there, which point up or down. Nothing happens unless the object
// is a flag. The result is always false.
// @retail 0xa36a0
bool c_weapon_effect_event::v11(long a, long const *entities, long c, void const *data)
{
    long object = simulation_entity_get_object(entities[0]);
    if (object != NONE)
    {
        byte *object_data = (byte *)((s_object_header *)g_object_headers->data)[object & 0xffff].object;
        byte *definition = g_tag_instances[*(long *)object_data & 0xffff].bytes;
        if (*(short *)(definition + 0x290) == 1)
        {
            long global_tag = *(long *)((byte *)g_globals_tag + 0x16c);
            byte *settings = *(byte **)(*(byte **)(g_tag_instances[global_tag & 0xffff].bytes + 0xc) + 0x534);
            byte const *event = (byte const *)data;
            long mode = *(long const *)event, effect;
            switch (mode)
            {
            case 0: effect = *(long *)(settings + 0xe0); break;
            case 1: effect = *(long *)(settings + 0xf0); break;
            default: effect = NONE; break;
            }
            if (effect != NONE)
            {
                byte const *source_position = event + 4;
                vector3f up = *g_real_math_up3d;
                s_effect_marker markers[5];
                markers[0].position = markers[1].position = markers[2].position =
                    markers[3].position = markers[4].position = *(point3f const *)source_position;
                markers[0].forward = *g_real_math_up3d;
                markers[1].forward = *g_real_math_down3d;
                markers[2].forward = *g_real_math_up3d;
                markers[3].forward.i = 0.0f - up.i;
                markers[3].forward.j = 0.0f - up.j;
                markers[3].forward.k = 0.0f - up.k;
                markers[4].forward = *g_real_math_up3d;
                markers[0].name = 0x700054c;
                markers[1].name = 0x70000c0;
                markers[2].name = 0x20000ca;
                markers[3].name = 0x8000550;
                markers[4].name = 0x400054f;
                s_effect_parameters parameters;
                memset(&parameters, 0, sizeof(parameters));
                parameters.color_b = parameters.color_a = 0xff808080;
                parameters.scale_a_function = 0;
                parameters.scale_b_function = 0;
                parameters.tint_color_index = 0;
                parameters.marker_name = 0;
                parameters.source = NULL;
                parameters.node_index = NONE;
                parameters.object_index = NONE;
                parameters.scale_b = parameters.scale_a = 1.0f;
                parameters.owner.object_index = NONE;
                parameters.owner.player_index = NONE;
                parameters.owner.team = NONE;
                parameters.tag_index = effect;
                parameters.marker_count = 5;
                parameters.markers = markers;
                parameters.flags = 4;
                effect_new_from_parameters(&parameters);
            }
        }
    }
    return false;
}
