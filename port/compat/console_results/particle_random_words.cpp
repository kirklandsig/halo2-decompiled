// port/compat/console_results/particle_random_words.cpp: a new particle's four random words
// (src/particle_spawning.cpp). Each is the upper half of one draw. Without optimization the fraction of a draw is
// rounded before it is cut to a word, and one in 150 comes out one lower.

#include "../../../src/particle_spawning.cpp"
#include "check.h"

static s_random_globals port_random;
static s_record_pool port_particles;
static byte port_particle[0x400], port_definition[0x400], port_spawn[0x100], port_system[0x100];
s_random_globals *g_random_seeds = &port_random;
s_record_pool *g_particle_pool = &port_particles;

/* the particle's own definition has no systems of its own */
class c_port_definition : public c_particle_tag_interface
{
};
static c_port_definition port_no_systems;

long record_pool_allocate(s_record_pool *) { return 0; }
real random_real_between(dword *, char const *, long, real, real) { return 0.0f; }
s_effect_particle_system_definition *s_particle_system_datum::find_definition() { return (s_effect_particle_system_definition *)port_definition; }
c_particle_tag_interface *particle_get_tag_interface(long) { return &port_no_systems; }
void __stdcall particle_evaluate_inputs(dword, s_particle_system_datum *, s_particle_location_datum *, s_particle_datum const *, real *) {}
void particle_initialize_at_point(s_particle_emitter_definition const *, s_particle_datum *, point3f const *, real const *, vector3f const *) {}

static void port_test(void)
{
	static s_particle_emitter_datum owner;
	static s_particle_input_cache state;
	int wrong = 0;

	port_particles.data = port_particle;
	((s_effect_particle_system_definition *)port_definition)->emitters = (s_particle_emitter_definition *)port_spawn;
	for (int i = 0; i < 4096; i++)
	{
		port_random.seed = port_seed = 278 + i;
		particle_emitter_spawn_at_point(&owner, (s_particle_system_datum *)port_system, 0, 0, 0, &state);
		port_draw();
		word const *words = &((s_particle_datum *)port_particle)->horizontal_flip_seed;
		for (int j = 0; j < 4; j++)
		{
			port_draw();
			int const lower = (word)(port_seed >> 16) - words[j];
			wrong += lower != 0 && lower != PORT_UNOPTIMIZED(1);
		}
	}
	printf("%d of 16384 words otherwise than the console's, which are the draws themselves\n", wrong);
	port_check(!wrong, "a new particle's random words");
}
