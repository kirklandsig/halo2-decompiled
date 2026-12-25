// port/compat/console_results/particle_random_words.cpp: a new particle's four random words
// (src/particle_spawning.cpp). Each is the upper half of one draw.

#include "../../../src/particle_spawning.cpp"
#include "check.h"

static s_random_globals port_random;
static s_record_pool port_particles;
static byte port_particle[0x400], port_definition[0x400], port_spawn[0x100], port_system[0x100];
static void *port_spawn_place = port_spawn;
s_random_globals *g_random_seeds = &port_random;
s_record_pool *g_particle_pool = &port_particles;

/* the particle's own definition has no systems of its own */
class c_port_definition : public c_particle_child_systems
{
public:
	void impact_effect_group() {}
	void impact_effect_index() {}
	void death_effect_group() {}
	void death_effect_index() {}
	void birth_effect_group() {}
	void birth_effect_index() {}
	long particle_system_count() { return 0; }
	s_effect_particle_system_definition *particle_system_at(word) { return 0; }
};
static c_port_definition port_no_systems;

long record_pool_allocate(s_record_pool *) { return 0; }
real random_real_between(dword *, char const *, long, real, real) { return 0.0f; }
s_effect_particle_system_definition *s_particle_system_datum::particle_system_lookup_source_block() { return (s_effect_particle_system_definition *)port_definition; }
c_particle_tag_interface *particle_get_tag_interface(long) { return (c_particle_tag_interface *)&port_no_systems; }
void __stdcall particle_evaluate_inputs(dword, void *, void *, void const *, real *) {}
void particle_initialize_at_point(s_particle_spawn_definition const *, s_particle_spawn_state *, point3f const *, real const *, vector3f const *) {}

static void port_test(void)
{
	static s_particle_list_head owner;
	static s_particle_input_cache state;
	int wrong = 0;

	port_particles.data = port_particle;
	*(void ***)((s_effect_particle_system_definition *)port_definition)->emitters = &port_spawn_place;
	for (int i = 0; i < 4096; i++)
	{
		port_random.seed = port_seed = 278 + i;
		particle_emitter_spawn_at_point(&owner, (s_particle_system_datum *)port_system, 0, 0, 0, &state);
		port_draw();
		word const *words = &((s_particle_spawn_record *)port_particle)->horizontal_flip_seed;
		for (int j = 0; j < 4; j++)
		{
			port_draw();
			wrong += words[j] != (word)(port_seed >> 16);
		}
	}
	printf("%d of 16384 words otherwise than the console's, which are the draws themselves\n", wrong);
	port_check(!wrong, "a new particle's random words");
}
