// @flags /O2 /Ob1 /arch:SSE /Gr
// Moving the emitters of a particle location along with the effect they belong to.

#include "base_definitions.h"
#include "effects.h"
#include "particle_emitter_transforms.h"
#include "collision_shape_tests.h"

/* Gives every emitter of a location its new place from the transform and from the offset and angles of its
   definition. The emitters are in the order of the definitions. for_first_person is true for a location on a first
   person model. No particles are spawned here. */
// @retail 0x248c60
void particle_location_move_emitters(s_particle_location_datum *particle_location, s_particle_system_datum *particle_system,
	transform4x3f const *matrix, bool for_first_person)
{
	long emitter_index = particle_location->first_emitter_index;
	s_effect_particle_system_definition *definition = particle_system->particle_system_lookup_source_block();
	long index = 0;
	particle_location->uses_view_transform = for_first_person;
	for (; emitter_index != NONE && index < definition->emitter_count; index++)
	{
		s_particle_emitter_datum *emitter = &((s_particle_emitter_datum *)g_particle_emitter_pool->data)[emitter_index & 0xffff];
		particle_emitter_set_transform(&definition->emitters[index], emitter, matrix);
		emitter_index = emitter->next_index;
	}
}
