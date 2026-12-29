// Check the four random words that src/effects/particle_spawning.cpp gives a new particle.
// The first draw sets the collision countdown. Each of the next four draws advances the 32-bit seed.
// The console stores its upper 16 bits as the particle's word. Without optimization the port rounds
// the random fraction before converting it to a word. About one word in 150 comes out one lower.

#include "../../../src/effects/particle_spawning.cpp"
#include "check.h"

static s_random_globals port_random;
static s_record_pool port_particles;
static s_particle_datum port_particle;
static s_effect_particle_system_definition port_definition;
static s_particle_emitter_definition port_spawn;
static s_particle_system_datum port_system;
s_random_globals *g_random_seeds = &port_random;
s_record_pool *g_particle_pool = &port_particles;

/* the particle's own definition has no systems of its own */
static c_particle_tag_interface port_no_systems;

long record_pool_allocate(s_record_pool *) { return 0; }
real random_real_between(dword *, char const *, long, real, real) { return 0.0f; }
s_effect_particle_system_definition *s_particle_system_datum::find_definition() { return &port_definition; }
c_particle_tag_interface *particle_get_tag_interface(long) { return &port_no_systems; }
void __stdcall particle_evaluate_inputs(dword, s_particle_system_datum *, s_particle_location_datum *, s_particle_datum const *, real *) {}
void particle_initialize_at_point(s_particle_emitter_definition const *, s_particle_datum *, point3f const *, real const *, vector3f const *) {}

static void port_test(void)
{
	static s_particle_emitter_datum owner;
	static s_particle_input_cache state;
	int const particle_count = 4096, words_per_particle = 4;
	int wrong = 0;

	port_particles.data = (byte *)&port_particle;
	port_definition.emitters = &port_spawn;
	for (int i = 0; i < particle_count; i++)
	{
		port_random.local_seed = port_seed = 278 + i;
		particle_emitter_spawn_at_point(&owner, &port_system, 0, 0, 0, &state);
		port_draw();
		word const words[words_per_particle] = { port_particle.horizontal_flip_seed, port_particle.sequence_seed,
			port_particle.property_seed, port_particle.mesh_seed };
		for (int j = 0; j < words_per_particle; j++)
		{
			port_draw();
			int const console_minus_particle = (word)(port_seed >> k_random_result_shift) - words[j];
			wrong += console_minus_particle != 0 && console_minus_particle != PORT_UNOPTIMIZED(1);
		}
	}
	printf("%d of %d words otherwise than the console's, which are the draws themselves\n",
		wrong, particle_count * words_per_particle);
	port_check(!wrong, "a new particle's random words");
}
