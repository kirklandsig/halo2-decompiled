// @flags /O2 /Gr
// The death effect of a particle and its removal from the emitter.

#include "base_definitions.h"
#include "effects.h"
#include "particle_effects.h"

// Checks the particle's death effect, clears its next link and lowers the emitter's count. A shared tag
// interface can select the parent's effect instead. The caller unlinks and releases the particle.
// @retail 0x248340
void particle_on_death(s_particle_system_datum *system, s_particle_datum *particle, s_particle_emitter_datum *emitter)
{
	c_particle_tag_interface *definition = particle_get_tag_interface(system->particle_system_lookup_source_block()->tag_index);
	if (definition->death_effect_index() != NONE)
	{
		long definition_index = system->particle_system_lookup_source_block()->tag_index;
		// Death supplies no impact, so a material response has no surface to play on.
		particle_trigger_effect(particle, definition_index, definition->death_effect_group(),
			definition->death_effect_index(), 0);
	}
	particle->next_index = NONE;
	--emitter->particle_count;
}
