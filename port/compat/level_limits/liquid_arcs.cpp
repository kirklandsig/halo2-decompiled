// Tests how many arcs of a liquid keep their own noise as time passes. There is room for three.
// A liquid is an effect such as a weapon beam. Its arcs waver, and the noise is the changing values that move them.
// Also tests a negative subdivision count. The game leaves the four starting segments undivided.
// @with src/base/record_pool.cpp

#include "../../../src/effects/liquids.cpp"
#include "../../../src/effects/liquid_draw.cpp"
#include "record_pools.h"

enum { ROOM = k_liquid_maximum_arcs, ARCS = 8, GUARD_VALUE = 77, ALL_NOISE_LEVELS = 0xffff };

s_tag_instance *g_tag_instances;
s_game_time_globals *g_game_time_globals;
s_random_globals *g_random_seeds;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
real __fastcall tag_function_evaluate(s_tag_data const *, real, real) { return 1.0f; }
real __fastcall random_real_between(dword *, char const *, long, real, real) { return 0.5f; }

static s_liquid_arc arcs[ARCS];
static s_liquid_definition definition;

/* The words after the liquid stand in for the next record in the pool.
   The test checks them for writes past the end of the liquid. */
static struct { s_liquid_instance liquid; long behind[ARCS * k_liquid_arc_noise_size / sizeof(long)]; } pool_data;

/* Returns the number of arcs whose opacity clock advances by one second, or NONE if
   the update writes past the liquid. */
static long moving_arcs(long count)
{
	long moving = 0;

	definition.arc_count = count;
	memset(pool_data.liquid.arc_noise, 0, sizeof(pool_data.liquid.arc_noise));
	for (long i = 0; i < (long)NUMBEROF(pool_data.behind); i++)
		pool_data.behind[i] = GUARD_VALUE;
	liquids_update(1.0f);
	for (long i = 0; i < (long)NUMBEROF(pool_data.behind); i++)
	{
		if (pool_data.behind[i] != GUARD_VALUE)
			return NONE;
	}
	for (long i = 0; i < ROOM; i++)
	{
		s_liquid_arc_noise const *noise = (s_liquid_arc_noise const *)liquid_get_arc_noise(0, i);
		moving += noise->time_offsets[_liquid_noise_opacity_offset] == 1.0f;
	}
	return moving;
}

static void port_test(void)
{
	static s_tag_instance tags[1];
	static s_game_time_globals time;
	static s_random_globals seeds;
	static s_liquid_arc_noise noise;
	static transform4x3f ends[k_liquid_arc_endpoint_count];

	limit_seconds(3);
	g_liquids = new_pool("liquid", 1, sizeof(s_liquid_instance));
	g_liquids->data = (byte *)&pool_data;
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
	arcs[0].active_levels = ALL_NOISE_LEVELS;
	s_sprite_strip_point *points = (s_sprite_strip_point *)memory_before_a_wall(
		k_liquid_maximum_arc_points * sizeof(s_sprite_strip_point));
	long count = liquid_build_noise_arc(false, 0, &arcs[0], &noise, ends, 0.0f, points);
	limit_check(count == k_liquid_base_segment_count + 1, "an arc whose segments are numbered below zero has the first four");
}
