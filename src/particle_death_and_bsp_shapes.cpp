// @flags /O2 /Gr
// The death effect of a particle and its removal from the emitter.

#include "base_definitions.h"
#include "effects.h"
#include "particle_effects.h"
#include "record_pool.h"

struct s_particle_impact;

// The particle's tag interface as far as it is needed here: v2 gives the group and v3 the index of the tag
// that is started when the particle dies.
class c_particle_death_effect_view
{
public:
	virtual void impact_effect_group() = 0;
	virtual void impact_effect_index() = 0;
	virtual dword death_effect_group() = 0;
	virtual long death_effect_index() = 0;
};

struct s_particle_emitter_count
{
	short field_00;
	short particle_count;
};

// Starts the particle's death effect if its tag has one, clears its link to the next particle and lowers the
// emitter's count. The caller unlinks and releases the particle.
// @retail 0x248340
void particle_on_death(s_particle_system_datum *system, s_particle_velocity_view *particle,
	s_particle_emitter_count *emitter)
{
	c_particle_death_effect_view *definition = (c_particle_death_effect_view *)particle_get_tag_interface(system->particle_system_lookup_source_block()->tag_index);
	if (definition->death_effect_index() != NONE)
	{
		long definition_index = system->particle_system_lookup_source_block()->tag_index;
		particle_trigger_effect(particle, definition_index, definition->death_effect_group(), definition->death_effect_index(), 0);
	}
	*(long *)((byte *)particle + 4) = NONE;
	--emitter->particle_count;
}
