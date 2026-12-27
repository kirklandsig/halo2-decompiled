// The arcs of one liquid. Each keeps a noise of its own while the liquid lives, and there is room for three. A level can
// also number the segments of an arc below zero, which means none.
// @with src/liquid_draw.cpp src/record_pool.cpp

#include "../../../src/liquids.cpp"
#include "sprite_strip.h"
#include "../network_limits/limits.h"

enum { ROOM = k_liquid_maximum_arcs, ARCS = 8, BEHIND = 77 };

s_tag_instance *g_tag_instances;
s_game_time_globals *g_game_time_globals;
s_random_globals *g_random_seeds;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
real __fastcall tag_function_evaluate(s_tag_data const *, real, real) { return 1.0f; }
real __fastcall random_real_between(dword *, char const *, long, real, real) { return 0.5f; }

long __stdcall liquid_build_noise_arc(bool reduced, dword seed, const s_liquid_arc *arc,
	const s_liquid_arc_noise *arc_noise, const transform4x3f *basis, real amplitude, s_sprite_strip_point *points);

static s_liquid_arc arcs[ARCS];
static s_liquid_definition definition;

/* One liquid, and behind it what the next one in the pool would have. */
static struct { s_liquid_instance liquid; long behind[ARCS * k_liquid_arc_noise_size / sizeof(long)]; } pool_data;

/* Lets time go on for a liquid with so many arcs. Returns the number of those whose noise moves, NONE when what stands
   behind the liquid is changed. */
static long moving_arcs(long count)
{
	long moving = 0;

	definition.arc_count = count;
	memset(pool_data.liquid.arc_noise, 0, sizeof(pool_data.liquid.arc_noise));
	for (long i = 0; i < (long)NUMBEROF(pool_data.behind); i++)
		pool_data.behind[i] = BEHIND;
	liquids_update(1.0f);
	for (long i = 0; i < (long)NUMBEROF(pool_data.behind); i++)
	{
		if (pool_data.behind[i] != BEHIND)
			return NONE;
	}
	for (long i = 0; i < ROOM; i++)
	{
		real const *time = (real const *)(liquid_get_arc_noise(0, i) + k_liquid_arc_noise_size) - 1;
		moving += *time == 1.0f;
	}
	return moving;
}

static void port_test(void)
{
	static s_tag_instance tags[1];
	static s_game_time_globals time;
	static s_random_globals seeds;
	static byte noise[k_liquid_arc_noise_size];
	static transform4x3f ends[2];
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(
		sizeof(s_record_pool) + sizeof(dword) + sizeof(s_liquid_instance));

	limit_seconds(3);
	record_pool_initialize_in_place(pool, "liquid", 1, sizeof(s_liquid_instance), 0, NULL);
	record_pool_activate(pool);
	pool->data = (byte *)&pool_data;
	g_liquids = pool;
	definition.arc_list = arcs;
	tags[0].bytes = (byte *)&definition;
	g_tag_instances = tags;
	g_game_time_globals = &time;
	g_random_seeds = &seeds;

	definition.marker_name = 1;
	definition.arc_count = ARCS;
	limit_check(liquid_create_or_retarget(0, 0) != NONE, "a liquid with too many arcs is made");
	limit_check(told > 0 && pool_data.behind[0] == 0, "it takes the first three, and the limit is told");
	told = 0;
	limit_check(moving_arcs(1) == 1 && moving_arcs(2) == 2 && moving_arcs(ROOM) == ROOM, "each arc of a liquid moves");
	limit_check(told == 0, "nothing is said");
	limit_check(moving_arcs(ROOM + 1) == ROOM && told > 0, "a fourth one is left out, and the limit is told");
	limit_check(moving_arcs(ARCS) == ROOM, "so are more of them");

	arcs[0].subdivision_exponent = -1;
	arcs[0].active_levels = 0xffff;
	s_sprite_strip_point *points = (s_sprite_strip_point *)memory_before_a_wall(257 * sizeof(s_sprite_strip_point));
	long count = liquid_build_noise_arc(false, 0, &arcs[0], (s_liquid_arc_noise const *)noise,
		ends, 0.0f, points);
	limit_check(count == 5, "an arc whose segments are numbered below zero has the first four");
}
