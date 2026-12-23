// port/compat/console_results_test.cpp: places where the same source line can
// give another result in the port than on the console, each compiled from the
// game's own file and compared with the console's numbers.
// console_results_test.py builds it once for each value of PORT_RESULT_TEST
// and each build level, and runs it.
//   1  the sound driver's fixed-point helpers (src/unknown_2221d0.cpp)
//   2  the camera shake's three angles and three offsets (src/unknown_153950.cpp)
//   3  the random points of a view's drifting layers (src/unknown_02b400.cpp)
//   4  a real too large for its byte (src/unknown_11eed0.cpp)
//   5  an object in no cluster beside a group of actors (src/unknown_26b230.cpp)
//   6  a vector made unit length (src/unknown_030290.cpp)
//   7  the same with a fallback, and the shared headers' copies (src/unknown_11fc80.cpp)
//   8  a new particle's four random words (src/unknown_247fd0.cpp)
//   9  a box's corners from its 16-bit places (src/unknown_2e0000.cpp)
//  10  the direction a player faces, from two angles (src/unknown_1502e0.cpp)
//  11  a direction's two angles (src/unknown_11cb00.cpp)
//  12  a unit's aim turned toward the direction it wants (src/unit_object_type.cpp)
//  13  the angle a rigid body turned in a physics step (src/unknown_31a8c0.cpp);
//     23 and 24 the same for two other kinds of motion (src/lane_a_motion_leaves.cpp,
//     src/unknown_31a0d0.cpp)
//  14  a player's movement held to full speed (src/unknown_1502e0.cpp)
//  15-22  a direction from two angles, in the other places that write it out: the
//     shared header, the fog (src/unknown_130f60.cpp), a projectile's aim
//     (src/projectiles.cpp), two cameras (src/unknown_23d970.cpp, 23d030.cpp),
//     src/unknown_0350e0.cpp, a player's controls (src/unknown_082b70.cpp) and
//     a sound's place (src/unknown_29f180.cpp)
//  25  a unit's aim held to the limits of its seat (src/unit_object_type.cpp)
//  26  the nearest points of two edges of touching bodies (src/unknown_308590.cpp)
//  27  the corner a triangle loses to an edge there (src/unknown_303360.cpp)
//  28  the cells a box and a sphere touch in a tree's grid (src/unknown_2ff8b0.cpp)
//  29  the squad an actor chooses to go to (src/unknown_1b2ff0.cpp)
// 22 and 28 wait for the source change they test: console_results_test.py leaves them out.
// 6, 7, 10 to 12, 14 to 22 and 25 rest on math.h: a root, a sine or a cosine stays
// in double until the source line stores it, as on the console's float unit.
// The console's numbers come from its processor's rules and from the order of
// the calls in the matched code; nothing here reads the player's executable.

#if PORT_RESULT_TEST == 1
#include "../../src/unknown_2221d0.cpp"
#elif PORT_RESULT_TEST == 2
#include "../../src/unknown_153950.cpp"
#elif PORT_RESULT_TEST == 3
#include "../../src/unknown_02b400.cpp"
#elif PORT_RESULT_TEST == 5
#include "../../src/unknown_26b230.cpp"
#elif PORT_RESULT_TEST == 6
#include "../../src/unknown_030290.cpp"
#elif PORT_RESULT_TEST == 7
#include "../../src/unknown_11fc80.cpp"
#include "../../include/normalize3d.h"
#include "../../include/point2f_normalize.h"
#include "../../include/unknown_11cc90.h"
#elif PORT_RESULT_TEST == 8
#include "../../src/unknown_247fd0.cpp"
#elif PORT_RESULT_TEST == 9
#include "../../src/unknown_2e0000.cpp"
#elif PORT_RESULT_TEST == 10 || PORT_RESULT_TEST == 14
#include "../../src/unknown_1502e0.cpp"
#elif PORT_RESULT_TEST == 11
#include "../../src/unknown_11cb00.cpp"
#elif PORT_RESULT_TEST == 12 || PORT_RESULT_TEST == 25
#include "../../src/unit_object_type.cpp"
#include "../../src/clamped_arccosine.cpp"
#include "../../src/unknown_0c7750.cpp"
#elif PORT_RESULT_TEST == 13
#include "../../src/unknown_31a8c0.cpp"
#elif PORT_RESULT_TEST == 23
#include "../../src/lane_a_motion_leaves.cpp"
#elif PORT_RESULT_TEST == 24
#include "../../src/unknown_31a0d0.cpp"
#elif PORT_RESULT_TEST == 26
#include "../../src/unknown_308590.cpp"
#include <string.h>
typedef float real; /* the file names no types of the game */
#elif PORT_RESULT_TEST == 27
#include "../../src/unknown_303360.cpp"
#include <string.h>
typedef float real; /* the file names no types of the game */
#elif PORT_RESULT_TEST == 28
#include "../../src/unknown_2ff8b0.cpp"
#include <string.h>
typedef float real; /* the file names no types of the game */
#elif PORT_RESULT_TEST == 29
#include "../../src/unknown_1b2ff0.cpp"
#include <string.h>
#elif PORT_RESULT_TEST == 15
#include "../../include/unknown_11c920.h"
#include "../../include/unknown_0259d0.h"
#include <math.h>
#include <string.h>
#include "../../include/vector_angles.h"
#elif PORT_RESULT_TEST == 16
#include "../../src/unknown_130f60.cpp"
#elif PORT_RESULT_TEST == 17
#include "../../src/projectiles.cpp"
#elif PORT_RESULT_TEST == 18
#include "../../src/unknown_23d970.cpp"
#elif PORT_RESULT_TEST == 19
#include "../../src/unknown_23d030.cpp"
#elif PORT_RESULT_TEST == 20
#include "../../src/unknown_0350e0.cpp"
#elif PORT_RESULT_TEST == 21
#include "../../src/unknown_082b70.cpp"
#elif PORT_RESULT_TEST == 22
#include "../../src/unknown_29f180.cpp"
#include <string.h>
typedef vec3 vector3f; /* the file's own name for it */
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

#if PORT_RESULT_TEST == 10 || (PORT_RESULT_TEST >= 15 && PORT_RESULT_TEST <= 22)
/* the two angles, and the direction the console gives */
static unsigned long const port_aims[][5] =
{
	{ 0xbf42ec2e, 0xbf8566ae, 0x3ebae939, 0xbeb22787, 0xbf5d0f3e },
	{ 0x3f3ac526, 0xbf78672f, 0x3ed7a8b4, 0x3ec0d493, 0xbf5337ba },
	{ 0x3fd7da92, 0xbd15fdf7, 0xbdebfc2c, 0x3f7e1f3f, 0xbd15f562 },
	{ 0xbf280c2b, 0x3f156226, 0x3f293cf9, 0xbf0261f7, 0x3f0d0c85 },
	{ 0x3dae123e, 0xbf6cdaeb, 0x3f197837, 0x3d513653, 0xbf4c7ae8 },
	{ 0xbf28fbfe, 0x3e25811d, 0x3f479668, 0xbf1aee68, 0x3e24c8e3 }
};
#endif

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

#elif PORT_RESULT_TEST == 5
static s_record_pool port_clumps;
static byte port_clump[0x50];
static s_match_globals port_map;
static s_slot_object_view port_object;
static s_record_pool port_objects;
static byte port_headers[12];
static int port_given, port_asked;
s_record_pool *g_4e0300 = &port_objects;
s_object_masks_storage g_object_masks_storage;
s_record_pool *g_502420 = &port_clumps;
s_match_globals *g_4e0348 = &port_map;

/* the clump's list of props is empty: nothing to sort */
extern "C" void __cdecl port_qsort(void *, size_t, size_t, int (__cdecl *)(void const *, void const *))
{
}

/* one object, in no cluster (index -1) */
s_object *function_baeb0(s_type_f1af8e *iterator)
{
	if (port_given)
		return NULL;
	port_given = 1;
	iterator->object_index = 0x10000;
	return (s_object *)&port_object;
}

s_object *function_badc0(long, dword)
{
	port_asked++;
	return NULL;
}

/* leaves the stack below it zero, or every bit set */
static __declspec(noinline) void port_fill_stack(int value)
{
	byte volatile room[0xc00];
	for (int i = 0; i < (int)sizeof(room); i++)
		room[i] = (byte)value;
}

static void port_test(void)
{
	s_clump_activity_view *clump = (s_clump_activity_view *)port_clump;

	port_clumps.data = port_clump;
	port_objects.data = port_headers;
	*(s_slot_object_view **)(port_headers + 8) = &port_object;
	port_object.first_child_index = port_object.next_object_index = NONE;
	*(short *)((byte *)&port_object + 0x2c) = NONE;
	port_map.list_count = 64;
	clump->first_prop = clump->first_actor = NONE;
	clump->update_state = 1;
	for (int value = 0; value < 2; value++)
	{
		port_given = port_asked = 0;
		port_fill_stack(value ? 0xff : 0);
		function_269870(0);
		printf("an object in no cluster is looked at %d times (the console once)\n", port_asked);
		port_check(port_asked == 1, "an object in no cluster is looked at");
	}
}

#elif PORT_RESULT_TEST == 6 || PORT_RESULT_TEST == 7
/* a vector, its length and the unit vector, as the console's float unit gives
   them: the squares and their sums are kept to 64 bits, the root is rounded to
   a real once. With the squares added as reals each of these lengths is one
   step of the last bit off. */
static unsigned long const port_vectors[][7] =
{
	{ 0x3f6de45f, 0x3f4f3450, 0x3e0d883c, 0x3f9eba5a, 0x3f3fd6bf, 0x3f271788, 0x3de4442a },
	{ 0x3e169821, 0xbedc341c, 0xbf5f8218, 0x3f7bfbcb, 0x3e18fe9f, 0xbedfb6a3, 0xbf63121b },
	{ 0x3e8265b5, 0xbd8a3cfd, 0x3eb7958b, 0x3ee3d15d, 0x3f128730, 0xbe1b56c8, 0x3f4e4b5f },
	{ 0x3e3dcac1, 0xbeb84b44, 0xbe8b4f5b, 0x3ef9c0e4, 0x3ec289f1, 0xbf3ce741, 0xbf0ecb52 },
	{ 0xbebfd343, 0xbe85fc80, 0x3e43d535, 0x3efda5ad, 0xbf419ac8, 0xbf073aac, 0x3ec5a63f },
	{ 0xbf05c9bf, 0xbf200dd9, 0xbe04a3de, 0x3f5339b0, 0xbf2225dd, 0xbf41fb50, 0xbe20c1b1 },
	{ 0x3d1bc54c, 0xbed8056b, 0xbea2bee2, 0x3f07951c, 0x3d930f28, 0xbf4bf0af, 0xbf19a4e2 },
	{ 0x3f1cb2b9, 0x3f25a1a1, 0xbf7c2857, 0x3fa9faa2, 0x3eebff81, 0x3ef973be, 0xbf3de21c },
};

static void port_normal(real (*normalize)(vector3f *), char const *what)
{
	int wrong = 0;

	for (int i = 0; i < 8; i++)
	{
		vector3f v = *(vector3f const *)port_vectors[i];
		real volatile length = normalize(&v);
		wrong += *(unsigned long *)&length != port_vectors[i][3] || memcmp(&v, &port_vectors[i][4], sizeof(v));
	}
	printf("%d of 8 vectors otherwise than the console's\n", wrong);
	port_check(!wrong, what);
}

#if PORT_RESULT_TEST == 6
static void port_test(void)
{
	port_normal(function_30bf0, "a vector made unit length");
}
#else
static real port_or(vector3f *v) { static vector3f const fallback = { 0.0f, 0.0f, 0.0f }; return function_1201a0(v, &fallback); }
static real port_shared(vector3f *v) { return normalize3d(v); }
static real port_inline(vector3f *v) { return normalize_inline(v); }

static void port_test(void)
{
	/* two numbers, the length and the unit pair */
	static unsigned long const pairs[][5] =
	{
		{ 0x3ee45d47, 0x3f7d58fd, 0x3f8af1dc, 0x3ed26040, 0x3f69642a },
		{ 0x3f52a01e, 0xbec301e2, 0x3f681967, 0x3f6850a0, 0xbed716ab },
		{ 0x3e9b0c60, 0x3e341c5b, 0x3eb34dd9, 0x3f5d5e7a, 0x3f00936c },
		{ 0xbec0abe2, 0xbf1598d1, 0x3f31ee9b, 0xbf0a9a67, 0xbf573b9a },
		{ 0x3cc2d53b, 0x3f5e497b, 0x3f5e5ed3, 0x3ce04c48, 0x3f7fe76e },
		{ 0x3e7c7268, 0xbf596866, 0x3f62620a, 0x3e8ebca6, 0xbf75d9c5 },
		{ 0x3f240b78, 0x3ee75f40, 0x3f48bbc9, 0x3f5135c5, 0x3f138979 },
		{ 0x3e9c946c, 0xbee8588b, 0x3f0c1745, 0x3f0f10d6, 0xbf544aed },
	};
	int wrong = 0, wrong_length = 0;

	port_normal(port_or, "a vector made unit length, or the fallback");
	port_normal(port_shared, "the shared header's copy");
	port_normal(port_inline, "the copy for files that expand it");
	for (int i = 0; i < 8; i++)
	{
		point2f p = *(point2f const *)pairs[i];
		real volatile length = magnitude2d((vector2f const *)pairs[i]);
		wrong_length += *(unsigned long *)&length != pairs[i][2];
		length = planar_normalize(&p);
		wrong += *(unsigned long *)&length != pairs[i][2] || memcmp(&p, &pairs[i][3], sizeof(p));
	}
	printf("%d and %d of 8 pairs otherwise than the console's\n", wrong, wrong_length);
	port_check(!wrong && !wrong_length, "the same in a plane");
}
#endif

#elif PORT_RESULT_TEST == 8
static s_random_globals port_random;
static s_record_pool port_particles;
static byte port_particle[0x400], port_definition[0x400], port_spawn[0x100], port_system[0x100];
static void *port_spawn_place = port_spawn;
s_random_globals *g_4e7408 = &port_random;
s_record_pool *g_51ec84 = &port_particles;

/* the particle's own definition has no systems of its own */
class c_port_definition : public c_248228
{
public:
	void function_248228() {}
	void function_248229() {}
	void function_24822a() {}
	void function_24822b() {}
	void function_24822c() {}
	void function_24822d() {}
	long function_24822e() { return 0; }
	s_effect_particle_system_definition *function_24822f(word) { return 0; }
};
static c_port_definition port_no_systems;

long record_pool_allocate(s_record_pool *) { return 0; }
real function_259d0(dword *, char const *, long, real, real) { return 0.0f; }
s_effect_particle_system_definition *s_particle_system_datum::function_1751d0() { return (s_effect_particle_system_definition *)port_definition; }
c_type_4e7709 *function_137bd0(long) { return (c_type_4e7709 *)&port_no_systems; }
void __stdcall function_173ba0(dword, void *, void *, void const *, real *) {}
void function_249aa0(s_particle_spawn_definition const *, s_particle_spawn_state *, point3f const *, real const *, vector3f const *) {}

static void port_test(void)
{
	static s_247fd3 owner;
	static s_247fd0 state;
	int wrong = 0;

	port_particles.data = port_particle;
	*(void ***)((s_effect_particle_system_definition *)port_definition)->unknown34 = &port_spawn_place;
	for (int i = 0; i < 4096; i++)
	{
		port_random.seed = port_seed = 278 + i;
		function_247fd0(&owner, (s_particle_system_datum *)port_system, 0, 0, 0, &state);
		port_draw();
		word const *words = &((s_248000 *)port_particle)->field_14;
		for (int j = 0; j < 4; j++)
		{
			port_draw();
			wrong += words[j] != (word)(port_seed >> 16);
		}
	}
	printf("%d of 16384 words otherwise than the console's, which are the draws themselves\n", wrong);
	port_check(!wrong, "a new particle's random words");
}

#elif PORT_RESULT_TEST == 9
static void port_test(void)
{
	/* the places on the three axes, and the corner the console gives for scales
	   of 327.67, 51.3 and 1021.7: a place times the scale's inverse. The first
	   two inverses stay on the float unit, the third is rounded to a real. */
	static struct { unsigned short place[3]; unsigned long corner[3]; } const boxes[] =
	{
		{ { 17135, 62402, 14207 }, { 0x42512c82, 0x44980d3a, 0x415e7bee } },
		{ { 57523, 47133, 18059 }, { 0x432f8d37, 0x4465b168, 0x418d674f } },
		{ { 64892, 23835, 31769 }, { 0x43460a6c, 0x43e84f59, 0x41f8c109 } },
		{ { 62789, 19432, 7867 }, { 0x433f9f67, 0x43bd654e, 0x40f665ae } },
		{ { 32151, 2838, 7500 }, { 0x42c43d78, 0x425d495c, 0x40eae712 } },
		{ { 27609, 33160, 23439 }, { 0x42a88461, 0x44219934, 0x41b78788 } }
	};
	static __m128 port_sweep[sizeof(class_2e1090) / 16 + 1];
	class_2e1090 *sweep = (class_2e1090 *)port_sweep;
	static endpoint_2e0f80 ends[3][2];
	element_2e1090 element;
	bounds_2e0020 bounds;
	int wrong = 0;

	sweep->scale.m128_f32[0] = 327.67f;
	sweep->scale.m128_f32[1] = 51.3f;
	sweep->scale.m128_f32[2] = 1021.7f;
	for (int i = 0; i < 3; i++)
		sweep->axes[i].data = ends[i];
	for (int i = 0; i < 6; i++)
		element.slots[i] = i == 2 || i == 3 || i == 5;
	for (int i = 0; i < 6; i++)
	{
		for (int j = 0; j < 3; j++)
			ends[j][0].value = ends[j][1].value = boxes[i].place[j];
		sweep->function_2e0020(&element, &bounds);
		wrong += memcmp(&bounds.lower, boxes[i].corner, 12) || memcmp(&bounds.upper, boxes[i].corner, 12);
	}
	printf("%d of 6 boxes otherwise than the console's\n", wrong);
	port_check(!wrong, "a box's corners from its places");
}

#elif PORT_RESULT_TEST == 10 || PORT_RESULT_TEST == 14
static s_record_pool port_players;
static byte port_player[0x21c], port_unit[0x400], port_header[12];
static s_record_pool port_objects;
static vector3f port_facing;
s_record_pool *g_4e8c24 = &port_players;
s_record_pool *g_4e0300 = &port_objects;

#if PORT_RESULT_TEST == 14
static vector3f port_ahead = { 1.0f, 0.0f, 0.0f };
vector3f *g_4687a8 = &port_ahead;
byte function_150380(long) { return 1; }
real function_30bf0(vector3f *) { return 1.0f; }
void function_e64e0(vector3f const *, vector3f const *direction, vector3f const *, bool, vector3f *result, short *) { *result = *direction; }

static void port_test(void)
{
	/* the stick's two numbers, and the same held to length 1: the root and its
	   inverse are not rounded on the way */
	static unsigned long const sticks[][4] =
	{
		{ 0xbf43e5b2, 0x3fa5afc1, 0xbf0246ec, 0x3f5c5f47 },
		{ 0xbf85ec4a, 0x3f12d012, 0xbf607d28, 0x3ef6186d },
		{ 0xbf94ab6b, 0xbf3508c8, 0xbf5aa8fa, 0xbf052175 },
		{ 0x3fb2e33e, 0xbf504dc4, 0x3f5d3c0d, 0xbf00ce9d },
		{ 0xbf5c9be3, 0x3f6ceaeb, 0xbf2e74bf, 0x3f3b5a55 },
		{ 0xbe845f83, 0x3f90198f, 0xbe65334c, 0x3f798142 }
	};
	int wrong = 0;

	port_players.data = port_player;
	port_objects.data = port_header;
	*(byte **)(port_header + 8) = port_unit;
	((s_tail_player *)port_player)->unit_index = 0;
	for (int i = 0; i < 6; i++)
	{
		vector3f movement = { 0.0f, 0.0f, 0.0f }, facing, held;
		memcpy(&movement, sticks[i], 8);
		function_150400(0, &port_ahead, &movement, &facing, &held);
		wrong += memcmp(&held, &sticks[i][2], 8) != 0;
	}
	printf("%d of 6 movements otherwise than the console's\n", wrong);
	port_check(!wrong, "a player's movement held to full speed");
}
#else
/* the unit's controls as the function hands them on: the direction at 0x34 */
byte function_150380(long) { return 0; }
void function_c6ef0(s_unit_state_c6ef0 *) {}
void function_c6de0(long, void *control) { port_facing = *(vector3f *)((byte *)control + 0x34); }

static void port_test(void)
{

	byte input[0x5c];
	int wrong = 0;

	port_players.data = port_player;
	port_objects.data = port_header;
	*(byte **)(port_header + 8) = port_unit;
	((s_tail_player *)port_player)->unit_index = NONE;
	for (int i = 0; i < 6; i++)
	{
		memset(input, 0, sizeof(input));
		memcpy(input + 4, port_aims[i], 8);
		function_1505f0(0, 0, input);
		wrong += memcmp(&port_facing, &port_aims[i][2], 12) != 0;
	}
	printf("%d of 6 directions otherwise than the console's\n", wrong);
	port_check(!wrong, "the direction a player faces");
}
#endif

#elif PORT_RESULT_TEST == 11
static void port_test(void)
{
	/* a direction, and its angle above the horizon: the root under the angle
	   reaches the arc tangent without being rounded to a real */
	static unsigned long const directions[][4] =
	{
		{ 0x3f6288d8, 0x3ef5a7f9, 0x3f583afb, 0x3f32b90f },
		{ 0x3e708af2, 0xbf3f2147, 0xbf7f175e, 0xbf67ac8f },
		{ 0x3f3e28c3, 0xbf14c222, 0xbf11ac74, 0xbf0afb35 },
		{ 0xbf172724, 0x3f61c79b, 0x3ec337a4, 0x3eb09505 },
		{ 0xbf5ea602, 0xbecb6885, 0x3e532b56, 0x3e5984dd },
		{ 0xbec29a63, 0x3f2314cd, 0xbd1dbc45, 0xbd54721e }
	};
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		vector2f angles;
		function_11df30(&angles, (vector3f const *)directions[i]);
		wrong += memcmp(&angles.j, &directions[i][3], 4) != 0;
	}
	printf("%d of 6 angles otherwise than the console's\n", wrong);
	port_check(!wrong, "a direction's angle above the horizon");
}

#elif PORT_RESULT_TEST == 12 || PORT_RESULT_TEST == 25
vector2f *function_11df30(vector2f *angles, vector3f const *v)
{
	angles->i = (real)atan2(v->j, v->i);
	angles->j = (real)atan2(v->k, sqrt(v->j * v->j + v->i * v->i));
	return angles;
}

real function_30bf0(vector3f *v)
{
	real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
	real inverse = 1.0f / length;

	v->i *= inverse;
	v->j *= inverse;
	v->k *= inverse;
	return length;
}

#if PORT_RESULT_TEST == 25
s_record_pool *g_4e0300;
static point3f port_origin;
point3f *g_468788 = &port_origin;
static real const *port_given; /* the frame's forward and up, the limits, the direction */

void function_b9fc0(long, vector3f *forward, vector3f *up)
{
	memcpy(forward, port_given, 12);
	memcpy(up, port_given + 3, 12);
}

void function_1420f0(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.0f;
	out->forward = *forward;
	out->left.i = forward->k * up->j - up->k * forward->j;
	out->left.j = up->k * forward->i - forward->k * up->i;
	out->left.k = forward->j * up->i - forward->i * up->j;
	out->up = *up;
	out->position = *position;
}

static void port_test(void)
{
	static struct { unsigned long given[13], after[3]; } const clamps[] =
	{
		{ { 0x3e6e2300, 0x3f34f2fb, 0xbf2b060e, 0x3cf5defb, 0x3f2e6d02, 0x3f3b3931, 0xbf112068, 0x3f6b9838, 0xbef9a704, 0x3f6e7e90, 0xbf33eeaf, 0xbf3560ec, 0x3d818702 },
		  { 0xbf138c6c, 0x3e503e12, 0xbf4a9ee3 } },
		{ { 0x3f281603, 0x3f37466f, 0x3e731763, 0xbd5804f2, 0x3eb7107b, 0xbf6eb210, 0xbe1d13a8, 0x3eb386c0, 0xbf307c0a, 0x3f528cd8, 0xbe5cb289, 0x3f74ecce, 0xbe482421 },
		  { 0x3ed85e42, 0x3f5dc88e, 0xbe884c72 } },
		{ { 0x3f230f27, 0xbf2ae905, 0x3ec55b41, 0xbf1c6eb7, 0xbe079361, 0x3f47ca43, 0xbdbfce60, 0x3eab46c0, 0xbea0bb60, 0x3e7cc1a8, 0xbe2ac332, 0xbf6e3804, 0x3ea6eab5 },
		  { 0x3ed89534, 0xbf3e4b25, 0x3f04a7ac } },
		{ { 0x3f1d94c4, 0x3e616e0a, 0x3f41b8b6, 0x3db72a7c, 0xbf79377a, 0x3e5782d4, 0xbeaffd18, 0x3d2c1c60, 0xbf3ed2b4, 0x3e5dfeb8, 0xbe1a6672, 0x3f4ae745, 0xbf173fbd },
		  { 0x3f0f20be, 0x3f4c1a75, 0x3e68f8af } },
		{ { 0x3f0e1e3f, 0x3f0fcd67, 0xbf1d086b, 0xbef44916, 0x3f51b449, 0x3ea2fcf3, 0xbee4d6a4, 0x3d92c4b0, 0xbf012b00, 0x3e5d4c78, 0x3f2b03d8, 0xbf0a5fd5, 0xbf02edd3 },
		  { 0x3f405ace, 0x3dceabf8, 0xbf26f01b } },
		{ { 0x3f2b1221, 0x3e63308e, 0x3f35c84a, 0xbf2ab15b, 0x3f1a1987, 0x3ee0f928, 0xbf4e9de0, 0x3e708738, 0xbe635a48, 0x3f467fe6, 0x3f5d0100, 0x3effa782, 0x3d966921 },
		  { 0x3f5b0d83, 0x3e810f8c, 0x3ee7691d } }
	};
	static s_record_pool pool;
	static s_unit_header header;
	static long room[0x100];
	s_unit *unit = (s_unit *)room;
	byte *state = (byte *)room + 0x360;
	int wrong = 0;

	pool.data = (byte *)&header;
	header.unit = unit;
	g_4e0300 = &pool;
	unit->unknown33e = 0x360;
	state[0] = 0x20;
	for (int i = 0; i < 6; i++)
	{
		vector3f direction;
		port_given = (real const *)clamps[i].given;
		memcpy(state + 4, port_given + 6, 16);
		memcpy(&direction, port_given + 10, 12);
		wrong += !function_cba50(0, &direction, false) || memcmp(&direction, clamps[i].after, 12) != 0;
	}
	printf("%d of 6 directions otherwise than the console's\n", wrong);
	port_check(!wrong, "a unit's aim held to the limits of its seat");
}
#else
static void port_test(void)
{
	/* the aim, the direction wanted and the speed of turning; the aim and the
	   speed a thirtieth of a second later, with a limit of 3 and an
	   acceleration of 20 */
	static struct { unsigned long given[9], after[6]; } const turns[] =
	{
		{ { 0xbf33eeaf, 0xbf3560ed, 0x3d818702, 0xbf42f72b, 0xbf239901, 0xbddc94e0, 0xbc86b280, 0x3e460970, 0x3ec4d020 },
		  { 0xbf33a3d8, 0xbf35cd77, 0x3d69aab4, 0x3eb7982c, 0xbec0a659, 0xbe8be9d4 } },
		{ { 0xbe5cb288, 0x3f74ecce, 0xbe482421, 0xbcf2a624, 0x3f7e47d6, 0xbde51117, 0xbe9de8f0, 0xb99e2000, 0xbf59d1f4 },
		  { 0xbe3653d5, 0x3f76f186, 0xbe471648, 0x3ecedafc, 0xbe5f20a8, 0xbfb9bdec } },
		{ { 0xbe2ac332, 0xbf6e3804, 0x3ea6eab6, 0x3c766d0c, 0xbf6e84cd, 0x3eb9cba0, 0xbf4a7f8c, 0xbf372850, 0x3fe8f42e },
		  { 0xbddd23fd, 0xbf6e7b82, 0x3eb1bdd2, 0xbf1d25bd, 0x3f487c4f, 0x3ff48f2c } },
		{ { 0xbe1a6672, 0x3f4ae744, 0xbf173fbd, 0xbd8c7890, 0x3f5be326, 0xbf01e99b, 0xbe6a8b40, 0xbf968ba8, 0xbe305420 },
		  { 0xbdfdb225, 0x3f4b9e53, 0xbf17e341, 0x3e9b992c, 0xbee1dcdf, 0xbf27a33a } },
		{ { 0x3f2b03d8, 0xbf0a5fd5, 0xbf02edd3, 0x3f371843, 0xbec4bac1, 0xbf157462, 0xbfc31524, 0xbec47978, 0x3fbfc4f2 },
		  { 0x3f3267b4, 0xbf073431, 0xbef86a51, 0xbc91bbb5, 0xbf334187, 0x3f3c9585 } },
		{ { 0x3f5d0100, 0x3effa783, 0x3d966921, 0x3f5c8303, 0x3eee4187, 0x3e509458, 0xbeedc3d8, 0x3f9105b2, 0x3fa68c90 },
		  { 0x3f592f44, 0x3f070c90, 0x3d356e20, 0xbe9eae25, 0x3ee46013, 0x3f1faa9c } },
		{ { 0xbf065227, 0x3f283e8c, 0x3f0a8512, 0xbf22b951, 0x3f15ff9b, 0x3f00acf1, 0x3fc33520, 0xbedd35d0, 0x3f8cf658 },
		  { 0xbf0f5660, 0x3f1d3034, 0x3f0e6a6b, 0x3f4114bd, 0xbef18106, 0x3fa3cdca } },
		{ { 0xbe8e90f6, 0xbf523d01, 0x3efefca1, 0xbe59c835, 0xbf6153c8, 0x3ed93fce, 0x3f21ee3c, 0xbff4c5d4, 0xbf17a774 },
		  { 0xbea1d9b0, 0xbf5436dc, 0x3eec3d2c, 0x3f863391, 0xbf40bd90, 0xbf22647f } }
	};
	static real const limits[4] = { -3.1415927f, 3.1415927f, -1.4f, 1.4f };
	int const count = sizeof(turns) / sizeof(turns[0]);
	int wrong = 0;

	for (int i = 0; i < count; i++)
	{
		vector3f after[2];
		memcpy(&after[0], &turns[i].given[0], 12);
		memcpy(&after[1], &turns[i].given[6], 12);
		function_c7840(NULL, &after[0], (vector3f const *)&turns[i].given[3], 1.0f / 30.0f, &after[1], limits, 3.0f, 20.0f);
		wrong += memcmp(after, turns[i].after, sizeof(after)) != 0;
	}
	printf("%d of %d turns otherwise than the console's\n", wrong, count);
	port_check(!wrong, "a unit's aim turned toward the direction it wants");
}
#endif

#elif PORT_RESULT_TEST == 13 || PORT_RESULT_TEST == 23 || PORT_RESULT_TEST == 24
unsigned long const g_415120[4] = { 0xffffffff, 0xffffffff, 0xffffffff, 0 };
void quaternion_319300::function_319300(quaternion_319300 const &, quaternion_319300 const &) { vector = _mm_setzero_ps(); }
void s_1d8d60::function_1d8d60() {}
void rotation_372500::function_372500(__m128 const *) {}
void vector_2db7a0::function_2db7a0(rotation_2db630 const &, vector_2db7a0 const &) { v = _mm_setzero_ps(); }

static void port_test(void)
{
	/* the body's radius, its angular speed about three axes, and the length
	   it kept for a thirtieth of a second */
	static unsigned long const steps[][5] =
	{
#if PORT_RESULT_TEST == 24
		{ 0xbd98ea60, 0xbed55260, 0x3e1578c8, 0x3f6caf8a, 0xbb271d2a },
		{ 0x3ebd9fa4, 0xbe996e64, 0xbe912cfc, 0x3f161610, 0x3c110002 },
		{ 0xbf7959dc, 0xbead4588, 0x3e3a0190, 0xbe7650f8, 0xbc71138d },
		{ 0xbf177dee, 0x3eda9f90, 0x3eefe604, 0x3f35f158, 0xbc99e481 },
		{ 0x3f2aaec4, 0x3d2609a0, 0x3f2aa66e, 0x3e911f20, 0x3c841599 },
		{ 0xbe87a5c4, 0xbf63a5ce, 0xbda34ea0, 0xbe95b988, 0xbc07ef68 }
#else
		{ 0xbee4ece0, 0x3f0f5eea, 0x3eec14e0, 0xbe7ca928, 0xbc3b1ba7 },
		{ 0xbf44d128, 0x3e808da0, 0x3eadf6c8, 0xbdd245a0, 0xbc368d32 },
		{ 0xbeb8baf0, 0xbe339808, 0x3eef1dfc, 0x3ef996d4, 0xbc097089 },
		{ 0x3f42129e, 0xbf22d18c, 0x3e448d08, 0x3f03d80e, 0x3cae02ea },
		{ 0xbec6b068, 0xbf2df6c0, 0x3f3fe120, 0x3e5ebf98, 0xbc5b51aa },
		{ 0x3f29919a, 0xbf530fd2, 0xbd603600, 0x3e142370, 0x3c97b97a }
#endif
	};
#if PORT_RESULT_TEST == 13
	typedef class_31a870 port_kind;
	solver_result_31a8c0 result;
#elif PORT_RESULT_TEST == 23
	typedef class_3193c0 port_kind;
#else
	typedef class_311890 port_kind;
#endif
	static __m128 port_motion[sizeof(port_kind) / 16 + 1];
	port_kind *motion = (port_kind *)port_motion;
	real step = 1.0f / 30.0f;
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		memset(port_motion, 0, sizeof(port_motion));
		memcpy(&motion->field_c, &steps[i][0], 4);
#if PORT_RESULT_TEST == 13
		memset(&result, 0, sizeof(result));
		for (int j = 0; j < 3; j++)
			((real *)&motion->transform_rotation)[j * 5] = 1.0f;
		memcpy(&result.angular_velocity, &steps[i][1], 12);
		motion->function_31a8c0(&step, 1.0f, &result);
#elif PORT_RESULT_TEST == 23
		memcpy(&motion->field_50, &steps[i][1], 12);
		motion->port_kind::integrate((lane_a_motion_step const *)&step);
#else
		memcpy(&motion->saved_50, &steps[i][1], 12);
		motion->port_kind::interpolate(1.0f, step);
#endif
		wrong += memcmp((real *)&motion->field_60 + 3, &steps[i][4], 4) != 0;
	}
	printf("%d of 6 steps otherwise than the console's\n", wrong);
	port_check(!wrong, "the length a rigid body turned in a step");
}

#elif PORT_RESULT_TEST == 26
static void port_test(void)
{
	/* the first segment's start and direction, the second's, and what the
	   console gives: its flags, the points' distance along the first axis,
	   and that distance squared */
	static struct { unsigned long given[12]; int flags; unsigned long offset, distance_squared; } const pairs[] =
	{
		{ { 0x3f0377b6, 0xbe8857bc, 0xbf78c566, 0x3ecfae30, 0x3f4cee7c, 0x3c7e2480,
		  0x3e0097e0, 0x3f0bd0c2, 0xbe45da98, 0x3f1f015a, 0xbf71932c, 0x3ea8adb4 }, 0, 0x3e92e5e2, 0x3f6bd8c4 },
		{ { 0xbe9b94d8, 0xbf068d52, 0x3ec6f9d0, 0x3d834a20, 0xbf6a7df0, 0xbc02a900,
		  0x3e1f95b0, 0xbf031e22, 0x3f166304, 0xbf5daebe, 0xbf64a734, 0x3eb81d88 }, 0, 0xbe056d7c, 0x3e007822 },
		{ { 0xbef8390c, 0xbe43d1b0, 0x3dd5bea0, 0x3f6df586, 0x3f0d5a9a, 0x3f77dcb0,
		  0x3e53bfb8, 0xbf6e4344, 0x3df16cb0, 0xbd80c8e0, 0xbcd5d740, 0x3ec60640 }, 0, 0xbef8f898, 0x3f783416 },
		{ { 0x3f5dc9ee, 0x3f1f5d84, 0xbe0863b8, 0xbec2acc4, 0xbe8d1440, 0x3f4fbd30,
		  0x3e5ef1e8, 0x3ef69bcc, 0xbf2e1d54, 0x3f4376f4, 0xbe625f78, 0x3f0b3a5a }, 0, 0x3c3a47c0, 0x3de9d93f },
		{ { 0x3d8e29b0, 0x3e942138, 0x3e58d718, 0xbf6292b4, 0xbf679fce, 0x3d9adf20,
		  0xbf0fd5e4, 0x3f39ab90, 0xbf1df936, 0x3f7a4d04, 0xbf1bb290, 0xbf21cc40 }, 0, 0x3ed53d6e, 0x3f99ad27 },
		{ { 0x3f5dc4f6, 0x3ea5cdc0, 0x3f1922b0, 0xbf16f54e, 0x3f08f5d6, 0xbf0b5944,
		  0x3e5fea28, 0x3f2f6ea8, 0x3d81f490, 0x3f1b2bb0, 0x3b8bd100, 0x3f4cbdcc }, 0, 0x3d94b4f8, 0x3c1198db }
	};
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		__m128 given[4];
		closest_points_308590 closest;
		memset(given, 0, sizeof(given));
		for (int j = 0; j < 4; j++)
			memcpy(&given[j], &pairs[i].given[3 * j], 12);
		int flags = function_308590(&given[0], &given[1], &given[2], &given[3], &closest);
		wrong += flags != pairs[i].flags || memcmp(&closest.offset, &pairs[i].offset, 4) != 0 ||
			memcmp(&closest.distance_squared, &pairs[i].distance_squared, 4) != 0;
	}
	printf("%d of 6 pairs otherwise than the console's\n", wrong);
	port_check(!wrong, "the nearest points of two edges");
}

#elif PORT_RESULT_TEST == 27
static void port_test(void)
{
	/* a triangle's corners, an edge's two ends, the three numbers kept from
	   the end before, and the corner the console drops */
	static struct { unsigned long given[15], kept[3]; int dropped; } const facets[] =
	{
		{ { 0x3e86d584, 0xbf1b724e, 0xbf015f22, 0xbe791608, 0x3cf096c0, 0xbec7c8dc,
		  0xbe9af22c, 0xbf2970e6, 0x3edfbb8c, 0x3f65ecca, 0x3e9b36ec, 0xbf7658e0,
		  0x3fdea591, 0xbd892f40, 0xbebb5b70 },
		  { 0x3f1f69b5, 0xbdd1bccd, 0xbe358537 }, 2 },
		{ { 0x3f1739f0, 0xbe25ff90, 0x3e2de4e8, 0xbea6a7b8, 0x3ece763c, 0xbf3ee42c,
		  0xbed9b984, 0x3e3d1158, 0x3f2912e4, 0xbf74539c, 0x3f0cff42, 0x3f644d76,
		  0xbfb178f7, 0x3f00c656, 0x3f904fb1 },
		  { 0x3f435233, 0x3b605599, 0xbfc9b64a }, 1 },
		{ { 0x3e0d6a58, 0xbf79cc8a, 0x3f6423d2, 0xbdab38f0, 0x3ef54f94, 0x3ec5b72c,
		  0x3f2fdf1e, 0x3ed9837c, 0x3f41c81a, 0x3f204b0e, 0x3f777cea, 0xbe36b7f0,
		  0x3c4bbe80, 0x3eb6f820, 0xbf8c5210 },
		  { 0xbe319542, 0x401587e3, 0xbf47b793 }, 0 },
		{ { 0xbce34780, 0xbd14e200, 0xbe679f48, 0xbea012f0, 0xbcc4b9c0, 0x3d127d80,
		  0x3f695772, 0xbf0f5d06, 0x3f343938, 0xbf69e958, 0x3d77cb60, 0x3f54e45a,
		  0xbfdf030b, 0xbd72fb20, 0x3f80f87d },
		  { 0xbf16b396, 0x3f3f49d0, 0xbca18ada }, 2 },
		{ { 0x3d99ea50, 0x3e17d378, 0xbe458268, 0x3ee7ef3c, 0xbee79ad8, 0xbf2915e4,
		  0x3d239380, 0x3ec7a290, 0x3f75615a, 0xbecfccdc, 0x3f4fcaea, 0x3f52683c,
		  0x3e968328, 0x3f178974, 0xbdf48510 },
		  { 0x3eb152b5, 0xbdae4911, 0xbc18d2cb }, 2 },
		{ { 0xbf030272, 0xbe640bb0, 0xbf01f822, 0xbe3d5df0, 0x3e856414, 0xbd936120,
		  0xbf762e4c, 0x3e16f920, 0xbf33b5de, 0x3e9990f8, 0x3efcc510, 0xbf0f2a08,
		  0xbc205200, 0xbf015d3a, 0xbfb4ad83 },
		  { 0x3ece8824, 0xbe07dbf9, 0xbdbc56c6 }, 2 }
	};
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		static __m128 port_search[sizeof(class_303360) / 16 + 1];
		class_303360 *search = (class_303360 *)port_search;
		segment_3037a0 segment;
		triangle_3037a0 triangle, before;
		int ends = 2, corners = 3, dropped = 2;
		memset(port_search, 0, sizeof(port_search));
		memset(&segment, 0, sizeof(segment));
		memset(&triangle, 0, sizeof(triangle));
		for (int j = 0; j < 3; j++)
			memcpy(&triangle.corners[j], &facets[i].given[3 * j], 12);
		for (int j = 0; j < 2; j++)
			memcpy(&segment.ends[j], &facets[i].given[9 + 3 * j], 12);
		memcpy(&search->edge_dots, facets[i].kept, 12);
		before = triangle;
		search->function_3037a0(&segment, &triangle, &ends, &corners, search_flag_3037a0(false), 1);
		for (int j = 1; j >= 0; j--)
			if (memcmp(&triangle.corners[j], &before.corners[2], 12) == 0)
				dropped = j;
		wrong += corners != 2 || dropped != facets[i].dropped;
	}
	printf("%d of 6 triangles lose another corner than on the console\n", wrong);
	port_check(!wrong, "the corner a triangle loses to an edge");
}

#elif PORT_RESULT_TEST == 28
static void port_test(void)
{
	/* a tree's origin and scale, a box's two corners, and the console's
	   cells: the upper corner's, then the lower's */
	static struct { unsigned long grid[4], bounds[6]; long cells[6]; } const boxes[] =
	{
		{ { 0xc2a1815c, 0xc21fd3be, 0xc211a2e2, 0x441b406b }, { 0xbf836b84, 0x40e04af7, 0xc0e5f68c, 0xbe931bb0, 0x40e6df30, 0xc0e131f8 },
		  { 0x0000c331, 0x0000726d, 0x0000473f, 0x0000c165, 0x000071ed, 0x000046e3 } },
		{ { 0xc1f40a9e, 0xc1a25e20, 0xc1f708ca, 0x44357c64 }, { 0x4114e466, 0xc00deaf0, 0x3fd145b6, 0x411cdf6d, 0xbfb15f27, 0x4026b516 },
		  { 0x0000724e, 0x0000359f, 0x00005ef3, 0x000070e4, 0x00003343, 0x00005c32 } },
		{ { 0xc288d9a8, 0xc234ccaf, 0xc20b07be, 0x440d6771 }, { 0x3f0bad30, 0x4113a1fe, 0xbf45a6e8, 0x3f50b6e6, 0x411dafc0, 0xbcaff380 },
		  { 0x000098fa, 0x000079a3, 0x00004cbe, 0x00009862, 0x00007840, 0x00004b16 } },
		{ { 0xc27e84c3, 0xc229dbed, 0xc146fcdc, 0x442d31af }, { 0xc0930de4, 0xc102dd87, 0xc0584c4e, 0xc08fd383, 0xc0e9a2a6, 0xc04b7adc },
		  { 0x0000a006, 0x00005f28, 0x0000190c, 0x00009fc1, 0x00005cc7, 0x00001882 } },
		{ { 0xc22b67fc, 0xc24527e8, 0xc1860c40, 0x4416ee61 }, { 0x3f21d5c4, 0x409f24ee, 0xc04beb4d, 0x3f8c0752, 0x40a10e1e, 0xc0132c62 },
		  { 0x000067a2, 0x0000801a, 0x00002217, 0x0000668b, 0x00007ff6, 0x00001fff } },
		{ { 0xc2b18a6b, 0xc2989000, 0xc28abe9e, 0x440c0036 }, { 0x40ffdad6, 0xc0881618, 0x408996f0, 0x41033690, 0xc06eff94, 0x409cb115 },
		  { 0x0000d41f, 0x00009eb2, 0x0000a276, 0x0000d3ac, 0x00009d8f, 0x0000a128 } }
	};
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		/* a tree whose first command ends the walk */
		static __m128 port_tree[8], port_box[8], port_sphere[8];
		class_300150 *box = (class_300150 *)port_box;
		class_3008d0 *sphere = (class_3008d0 *)port_sphere;
		s_query_bounds bounds;
		__m128 centre;
		memset(&bounds, 0, sizeof(bounds));
		memset(&centre, 0, sizeof(centre));
		memcpy(port_tree, boxes[i].grid, 16);
		memcpy(&bounds.minimum, &boxes[i].bounds[0], 12);
		memcpy(&bounds.maximum, &boxes[i].bounds[3], 12);
		memcpy(&centre, &boxes[i].bounds[0], 12);
		box->function_300150(port_tree, &bounds, 0);
		sphere->function_3008d0(port_tree, &centre, 0);
		wrong += memcmp(box->upper, &boxes[i].cells[0], 12) != 0 || memcmp(box->lower, &boxes[i].cells[3], 12) != 0;
		wrong += memcmp(sphere->centre, &boxes[i].cells[3], 12) != 0;
	}
	printf("%d of 12 places in other cells than on the console\n", wrong);
	port_check(!wrong, "the cells a box and a sphere touch");
}

#elif PORT_RESULT_TEST == 29
/* the game's pool of actors and its scenario */
s_record_pool *g_4f55f0;
s_palette_source_globals *g_4e0350;

/* two squads of one encounter, in turn */
static int port_squad;
void function_204ec0(s_squad_iterator *iterator, short, short, short)
{
	memset(iterator, 0, sizeof(*iterator));
	port_squad = 0;
}
short function_205010(s_squad_iterator *iterator)
{
	*(short *)(iterator->unknown00 + 2) = (short)port_squad;
	return port_squad < 2 ? (short)port_squad++ : (short)NONE;
}
bool function_2104b0(short, point3f const *, point3f *) { return false; }

static void port_test(void)
{
	/* the first squad's place is far ahead of the actor, the second's near
	   it and a little aside: the console measures the turn to each by a
	   direction of unit length, so the near one wins */
	static real const places[2][3] = { { 5.0f, 0.0f, 0.0f }, { 1.0f, 0.2f, 0.0f } };
	static byte squads[2 * 0x88], encounter[0x38], scenario[0x200], pool[sizeof(*g_4f55f0)];
	static s_actor_view actor;
	byte *at = squads;
	s_squad_choice choice = { 0, NONE, NONE };

	memcpy(encounter + 0x34, &at, 4);
	at = encounter;
	memcpy(scenario + 0x16c, &at, 4);
	for (int i = 0; i < 2; i++)
	{
		s_type_c3b527 *target = (s_type_c3b527 *)(squads + i * 0x88 + 0x24);
		memcpy(&target->point, places[i], 12);
		target->output_index = NONE;
	}
	memcpy(&g_4e0350, &(at = scenario), 4);
	memcpy(&g_4f55f0, &(at = pool), 4);
	at = (byte *)&actor;
	memcpy(&g_4f55f0->data, &at, 4);
	actor.unknown290.i = 1.0f;
	bool found = function_1b3070(0, &choice);
	printf("the actor chooses squad %d (the console 1)\n", choice.unknown6);
	port_check(found && choice.unknown6 == 1 && choice.tried == 2, "the squad an actor goes to");
}

#elif PORT_RESULT_TEST >= 15 && PORT_RESULT_TEST <= 22
/* the direction from the two angles at given */
#if PORT_RESULT_TEST == 15
static void port_direct(vector3f *out, real const *given) { direction_from_angles(out, given[0], given[1]); }
#elif PORT_RESULT_TEST == 16
static void port_direct(vector3f *out, real const *given) { fog_direction_from_angles(out, (s_fog_angles const *)given); }
#elif PORT_RESULT_TEST == 17
static void port_direct(vector3f *out, real const *given) { projectile_aim_direction_from_angles(out, (s_projectile_aim_angles const *)given); }
#elif PORT_RESULT_TEST == 18
static void port_direct(vector3f *out, real const *given)
{
	static byte room[sizeof(s_observer_state)];
	s_observer_state *observer = (s_observer_state *)room;
	observer->yaw = given[0];
	observer->pitch = given[1];
	camera_direction_23de50(observer, out);
}
#elif PORT_RESULT_TEST == 19
static void port_direct(vector3f *out, real const *given)
{
	static byte room[sizeof(s_camera_state_23d030)];
	s_camera_state_23d030 *state = (s_camera_state_23d030 *)room;
	state->yaw = given[0];
	state->pitch = given[1];
	orbit_direction_23d790(state, out);
}
#elif PORT_RESULT_TEST == 20
/* the file's start-up reads these */
extern real const g_45dc10 = 1.0f, g_45dc98 = 1.0f;
static void port_direct(vector3f *out, real const *given) { direction_from_angle_pair((s_angle_pair const *)given, out); }
#elif PORT_RESULT_TEST == 21
void function_c6ef0(s_unit_state_c6ef0 *) {}
static void port_direct(vector3f *out, real const *given)
{
	static byte input[0x100], state[0x100];
	memcpy(input, given, 8);
	function_82740((s_weapon_activity_result const *)input, (s_unit_state_c6ef0 *)state);
	memcpy(out, state + 0x34, 12);
}
#else
static void port_direct(vector3f *out, real const *given)
{
	static byte place[0x100];
	real from[3] = { 0.0f, given[0], given[1] };
	byte *cursor = place;
	function_29f2e0(place, (word *)from, &cursor);
	memcpy(out, place + 0x28, 12);
}
#endif

static void port_test(void)
{
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		vector3f direction;
		port_direct(&direction, (real const *)port_aims[i]);
		wrong += memcmp(&direction, &port_aims[i][2], 12) != 0;
	}
	printf("%d of 6 directions otherwise than the console's\n", wrong);
	port_check(!wrong, "a direction from two angles");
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
