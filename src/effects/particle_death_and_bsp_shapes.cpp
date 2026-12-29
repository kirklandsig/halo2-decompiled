// @flags /O2 /Gr
// A dying particle leaves its emitter and may start a sound or effect.
// The build uses this filename to place the function in link order. The file holds no code for BSP shapes.

#include "base_definitions.h"
#include "effects.h"
#include "particle_effects.h"
#include "particle_tag_interface.h"

// Tries to play the particle's death effect, clears its next link and lowers the emitter's count.
// The caller unlinks and releases the particle.
// All particle tags of one kind (sprite or model) share one interface object. In a system attached to a particle
// of another system, the second find_definition points the interface of the parent's kind at the parent's tag.
// If both are of one kind, the test below checks the child's death effect. The parent's tag then supplies
// the group and index passed to particle_trigger_effect. Those values may produce no effect.
// @retail 0x248340
void particle_on_death(s_particle_system_datum *system, s_particle_datum *particle, s_particle_emitter_datum *emitter)
{
	c_particle_tag_interface *definition = particle_get_tag_interface(system->find_definition()->tag_index);
	if (definition->death_effect_index() != NONE)
	{
		long definition_index = system->find_definition()->tag_index;
		// Death supplies no impact, so a material response has no surface to play on.
		particle_trigger_effect(particle, definition_index, definition->death_effect_group(),
			definition->death_effect_index(), 0);
	}
	particle->next_index = NONE;
	--emitter->particle_count;
}
