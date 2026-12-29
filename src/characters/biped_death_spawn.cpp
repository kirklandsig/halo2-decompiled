// @flags /O2 /arch:SSE /Gr
/* Lets new characters appear where a biped is destroyed (damage_destroy_object), if its definition says
   so. */

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "simulation_entity_create.h"
#include "actor_lifecycle.h"

enum
{
	_biped_death_spawn_bit = 8
};

// Spawns the character specified by the dead biped's definition at its position if death spawning is enabled.
// actor_spawn_on_unit_death reads the count as a signed short and defaults to three creatures for a swarm
// if the count is zero or negative.
// @retail 0xe6460
void __stdcall biped_spawn_characters_on_death(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_biped_definition *definition =
		(s_biped_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	long character_tag_index = definition->biped.death_spawn_character.tag_index;

	if (character_tag_index != NONE && TEST_FIELD_BIT((definition->biped.flags >> _biped_death_spawn_bit) & 1))
	{
		point3f position;

		object_get_world_position(object_index, &position);
		actor_spawn_on_unit_death(&position, object_index, character_tag_index,
			definition->biped.death_spawn_count);
	}
}
