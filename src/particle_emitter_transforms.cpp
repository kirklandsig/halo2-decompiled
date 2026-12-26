// @flags /O2 /Ob1 /arch:SSE /Gr
// Moving the emitters of a particle location along with the effect they belong to.

#include "base_definitions.h"
#include "effects.h"
#include "particle_emitter_transforms.h"
#include "collision_shape_tests.h"

// Move existing emitters in definition order without spawning particles.
// First person locations keep their transforms relative to the camera.
// @retail 0x248c60
void particle_location_move_emitters(s_particle_location_datum *particle_location, s_particle_system_datum *particle_system,
	transform4x3f const *matrix, bool for_first_person)
{
	long emitter_index = particle_location->first_emitter_index;
	s_effect_particle_system_definition *definition = particle_system->particle_system_lookup_source_block();
	long definition_index = 0;
	particle_location->uses_view_transform = for_first_person;
	for (; emitter_index != NONE && definition_index < definition->emitter_count; definition_index++)
	{
		s_particle_emitter_datum *emitter = DATUM(g_particle_emitter_pool, s_particle_emitter_datum, emitter_index);
		particle_emitter_set_transform(&definition->emitters[definition_index], emitter, matrix);
		emitter_index = emitter->next_index;
	}
}
