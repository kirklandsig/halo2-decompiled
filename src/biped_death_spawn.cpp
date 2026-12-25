// @flags /O2 /arch:SSE /Gr
/* Lets new characters appear where a biped is destroyed (damage_destroy_object), if its definition says
   so. */

#include "base_definitions.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "globals.h"
#include "simulation_entity_create.h"
#include "actor_lifecycle.h"

struct s_biped_death_spawn_header
{
    byte unknown00[8];
    byte *object;
};

// Bit 8 at +0x1f0 enables spawning the character named at +0x30c. For a swarm, +0x310 gives the
// creature count. actor_spawn_on_unit_death uses three creatures if the count is zero or negative.
// @retail 0xe6460
void __stdcall biped_spawn_characters_on_death(long object_index)
{
    s_object_common_datum *object = (s_object_common_datum *)((s_biped_death_spawn_header *)g_object_headers->data)[object_index & 0xffff].object;
    byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
    long character_index = *(long *)(definition + 0x30c);

    if (character_index != NONE && TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 8) & 1))
    {
        point3f position;

        object_get_world_position(object_index, &position);
        actor_spawn_on_unit_death(&position, object_index, character_index, *(word *)(definition + 0x310));
    }
}
