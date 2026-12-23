// port/compat/console_results_test.cpp: four places where the same source
// line can give another result in the port than on the console, each compiled
// from the game's own file and compared with the console's numbers. console_results_test.py builds it once for each value of
// PORT_RESULT_TEST and each build level, and runs it.
//   1  the sound driver's fixed-point helpers (src/unknown_2221d0.cpp)
//   2  the camera shake's three angles and three offsets (src/unknown_153950.cpp)
//   3  the random points of a view's drifting layers (src/unknown_02b400.cpp)
//   4  a real too large for its byte (src/unknown_11eed0.cpp)
// The console's numbers come from its processor's rules and from the order of
// the calls in the matched code; nothing here reads the player's executable.

#if PORT_RESULT_TEST == 1
#include "../../src/unknown_2221d0.cpp"
#elif PORT_RESULT_TEST == 2
#include "../../src/unknown_153950.cpp"
#elif PORT_RESULT_TEST == 3
#include "../../src/unknown_02b400.cpp"
#else
#include "../../src/unknown_11eed0.cpp"
#endif

extern "C" int __cdecl printf(char const *, ...);

static int port_failed;

static void port_check(bool right, char const *what)
{
	printf("%s: %s\n", right ? "ok" : "FAIL", what);
	port_failed += !right;
}

/* the game's random step, and its result as a real in [0, 1] */
static unsigned long port_seed;
static real port_draw(void)
{
	port_seed = port_seed * 1664525 + 1013904223;
	return (real)(port_seed >> 16) * (1.0f / 65535.0f);
}

static bool port_near(real a, real b)
{
	real apart = a - b;
	return apart < 0.0001f && apart > -0.0001f;
}

#if PORT_RESULT_TEST == 1
/* the float unit's tag word: 0xffff when its stack is empty */
static unsigned int port_tags(void)
{
	unsigned short state[14];
	__asm { fnstenv state }
	__asm { fldenv state }
	return state[4];
}

static real port_twice(real x) { return x + x; }
static real (*volatile port_any)(real) = port_twice;

static void port_test(void)
{
	static real const value[] = { 0.0f, 0.25f, 0.5f, 1.0f, 2.0f, -0.25f, -1.0f, -3.0f, 0.125f, 0.75f };
	static long const console[] = { 0, 0x1fffff, 0x3fffff, 0x7fffff, 0x7fffff, 0xe00000, 0x800000, 0x800000,
		0xfffff, 0x5fffff };
	int wrong = 0, left = 0, lost = 0;

	for (int i = 0; i < 10; i++)
	{
		unsigned int before = port_tags();
		wrong += function_2221d0(value[i]) != console[i];
		left += port_tags() != before;
		lost += port_any(1.5f) != 3.0f;
	}
	printf("%d of 10 results wrong, %d of 10 calls leave a value on the float unit's stack, %d of 10 later results lost\n",
		wrong, left, lost);
	port_check(!wrong, "a sound effect's parameter in fixed point");
	port_check(!left && !lost, "the float unit's stack after it");
}

#elif PORT_RESULT_TEST == 2
static s_game_speed port_speed;
static s_speed_table port_table;
static s_random_globals port_random;
static transform4x3f port_identity;
static real port_angles[3];
static point3f port_offset;
s_game_speed *g_510c5c = &port_speed;
s_speed_table *g_502120 = &port_table;
s_random_globals *g_4e7408 = &port_random;
transform4x3f *g_4687d0 = &port_identity;

void function_141ce0(real a, real b, real c, transform4x3f *)
{
	port_angles[0] = a;
	port_angles[1] = b;
	port_angles[2] = c;
}

int __fastcall function_142a60(transform4x3f const *, transform4x3f const *shake, transform4x3f *)
{
	port_offset = shake->position;
	return 0;
}

static void port_test(void)
{
	transform4x3f matrix = port_identity;
	bool angles = true, offsets = true;

	port_speed.flags = 1;
	*(real *)&port_speed.value20 = 1.0f;
	port_speed.angles[0] = port_speed.angles[1] = port_speed.angles[2] = 1.0f;
	port_speed.point.x = port_speed.point.y = port_speed.point.z = 1.0f;
	port_random.seed = port_seed = 277;
	for (int i = 0; i < 100; i++)
	{
		function_1546f0(0, &matrix);
		port_draw();
		port_draw();
		real angle = port_draw() * 2.0f - 1.0f;
		port_draw();
		port_draw();
		real offset = port_draw() * 2.0f - 1.0f;
		if (i == 0)
			printf("angles %g %g %g (the console %g for all three), offsets %g %g %g (%g)\n", port_angles[0],
				port_angles[1], port_angles[2], angle, port_offset.x, port_offset.y, port_offset.z, offset);
		angles = angles && port_near(port_angles[0], angle) && port_near(port_angles[1], angle) &&
			port_near(port_angles[2], angle);
		offsets = offsets && port_near(port_offset.x, offset) && port_near(port_offset.y, offset) &&
			port_near(port_offset.z, offset);
	}
	port_check(angles, "the camera shake's three angles share one draw");
	port_check(offsets, "its three offsets share one draw");
	port_check(port_random.seed == port_seed, "six steps of the random seed a call");
}

#elif PORT_RESULT_TEST == 3
static s_random_globals port_random;
static s_tag_instance port_tags[2];
static byte port_definition[0x400];
static transform4x3f port_identity;
s_random_globals *g_4e7408 = &port_random;
s_tag_instance *g_4e3b44 = port_tags;
transform4x3f *g_4687d0 = &port_identity;

/* what the file's start-up line reads and the function below calls */
extern real const g_45e628 = 1.0f;
s_frame_storage g_frame_storage;
s_frame_parameters_12a50 g_frame_parameters;

void point2f_set(point2f *point, real x, real y)
{
	point->x = x;
	point->y = y;
}

void function_141590(transform4x3f const *, transform4x3f *) {}
int __fastcall function_142a60(transform4x3f const *, transform4x3f const *, transform4x3f *) { return 0; }

/* the first call for a view draws its four points; with no depth
   to fill (every bound 0) it ends soon after */
static void port_test(void)
{
	bool same = true;

	port_tags[1].bytes = port_definition;
	g_4857b8 = 1;
	for (int i = 0; i < 100; i++)
	{
		port_random.seed = port_seed = 277 + i;
		g_4b9a04[0].initialized = false;
		function_27aa0();
		for (int j = 0; j < 4; j++)
		{
			point2f const *point = &g_4b9a04[0].points[j];
			port_draw();
			real both = port_draw();
			if (i == 0)
				printf("point %d (%g, %g) (the console (%g, %g))\n", j, point->x, point->y, both, both);
			same = same && port_near(point->x, both) && port_near(point->y, both);
		}
	}
	port_check(same, "a random point's two coordinates share one draw");
}

#else
static void port_test(void)
{
	real volatile high = 1.0f, value = 2.5f;
	int result = function_11f470(0.0f, high, value);

	printf("2.5 on a scale from 0 to 1 gives the byte %d (the console %d)\n", result, 637 & 0xff);
	port_check(result == (637 & 0xff), "a real too large for its byte keeps the low bits");
}
#endif

extern "C" int __cdecl main(void)
{
	port_test();
	return port_failed != 0;
}
