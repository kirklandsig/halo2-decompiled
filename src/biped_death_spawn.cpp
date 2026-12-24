// @flags /O2 /arch:SSE /Gr
/* Lets new characters appear where a biped is destroyed (damage_destroy_object), if its definition says
   so. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

struct s_biped_death_spawn_header
{
    byte unknown00[8];
    byte *object;
};

point3f *object_get_world_position(long object_index, point3f *result);
long actor_spawn_on_unit_death(point3f const *point, long unit_index, long character_index, short mode);

// Spawns the character that the definition names (+0x30c), if bit 8 of the definition's flags (+0x1f0) is
// set. The count (+0x310) is used only for a swarm character: it is the number of creatures.
// @retail 0xe6460
void __stdcall biped_spawn_characters_on_death(long object_index)
{
    byte *object = ((s_biped_death_spawn_header *)g_object_headers->data)[object_index & 0xffff].object;
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    long character_index = *(long *)(definition + 0x30c);

    if (character_index != NONE && TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 8) & 1))
    {
        point3f position;

        object_get_world_position(object_index, &position);
        actor_spawn_on_unit_death(&position, object_index, character_index, *(word *)(definition + 0x310));
    }
}
