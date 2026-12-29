// Tests how many segments the game draws in a liquid arc and how many levels of noise it advances.
// A liquid such as a weapon beam has arcs that waver. The level says how often to halve the four starting segments.
// There is room for 256 segments. At that limit the game advances eight levels of noise.

#include "../../../src/effects/liquid_draw.cpp"
#include "../../../src/base/math/random_real_between.cpp"
#include "../network_limits/limits.h"

enum { POINTS = k_liquid_maximum_arc_points, LEVELS = k_liquid_noise_level_count, ALL_NOISE_LEVELS = 0xffff };

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
real __fastcall tag_function_evaluate(s_tag_data const *, real, real) { return 1.0f; }

static s_liquid_arc arc;
static s_liquid_arc_noise noise;

/* Returns the number of points in the arc, or NONE if either end fails the check of its x coordinate.
   Each subdivision halves the segments. Reduced detail skips up to two subdivisions. */
static long points_of(short exponent, bool reduced)
{
	static transform4x3f ends[k_liquid_arc_endpoint_count];
	s_sprite_strip_point *points = (s_sprite_strip_point *)memory_before_a_wall(POINTS * sizeof(s_sprite_strip_point));

	ends[_liquid_arc_end].position.x = 8.0f;
	arc.subdivision_exponent = exponent;
	arc.active_levels = ALL_NOISE_LEVELS;
	arc.vertical_bias = 1.0f;
	long count = liquid_build_noise_arc(reduced, 0, &arc, &noise, ends, 0.0f, points);
	return points[0].position.x == 0.0f && fabs(points[count - 1].position.x - 8.0f) < 0.001f ? count : NONE;
}

/* Returns the number of noise levels whose phase advances by half a cycle in one second.
   Returns NONE if the update changes any of the test values after the noise record. */
static long noises_of(short exponent)
{
	enum { EXTRA_VALUES = 32, EXTRA_RATES = 16 };
	struct { s_liquid_arc_noise noise; real guard[EXTRA_VALUES]; } record;
	struct { s_liquid_arc arc; real extra_rates[EXTRA_VALUES]; } definition;
	long count = 0;

	memset(&record, 0, sizeof(record));
	memset(&definition, 0, sizeof(definition));
	definition.arc.subdivision_exponent = exponent;
	/* The console reads rates past the nine of the arc when the level asks for more. */
	real *rates = (real *)((byte *)&definition + offsetof(s_liquid_arc, rates));
	for (long i = 0; i < LEVELS + EXTRA_RATES; i++)
		rates[i] = 0.5f;
	liquid_noise_advance(&record.noise, &definition.arc, 1.0f);
	for (long i = 0; i < (long)NUMBEROF(record.guard); i++)
	{
		if (record.guard[i] != 0.0f)
			return NONE;
	}
	for (long i = 0; i < LEVELS; i++)
		count += record.noise.phases[i] == 0.5f;
	return count;
}

static void port_test(void)
{
	limit_check(points_of(2, false) == 17 && points_of(5, false) == 129, "an arc has its points");
	limit_check(points_of(6, false) == POINTS && points_of(6, true) == 65, "the finest one has 257, and 65 where less is drawn");
	limit_check(noises_of(2) == 4 && noises_of(6) == 8, "each level of its noise goes on with time");
	limit_check(told == 0, "nothing is said");
	limit_check(noises_of(20) == 8, "with too many levels the first eight go on");
	limit_check(told > 0, "the limit is told");
	limit_check(points_of(7, false) == POINTS && points_of(12, false) == POINTS, "an arc with too many segments has 257 points");
}
