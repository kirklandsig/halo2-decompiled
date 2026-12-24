// port/compat/console_results_test.cpp: places where the same source line can
// give another result in the port than on the console, each compiled from the
// game's own file and compared with the console's numbers.
// console_results_test.py builds it once for each value of PORT_RESULT_TEST
// and each build level, and runs it.
//   1  the sound driver's fixed-point helpers (src/sound_dsp_fixed_point.cpp)
//   2  the camera shake's three angles and three offsets (src/camera_effects.cpp)
//   3  the random points of a view's drifting layers (src/view_projection_and_weather.cpp)
//   4  a real too large for its byte (src/motion_smoothing.cpp)
//   5  an object in no cluster beside a group of actors (src/ai_clumps.cpp)
//   6  a vector made unit length (src/render_light_setup.cpp)
//   7  the same with a fallback, and the shared headers' copies (src/polygon_clip_and_projection.cpp)
//   8  a new particle's four random words (src/particle_spawning.cpp)
//   9  a box's corners from its 16-bit places (src/havok_sweep_box_bounds.cpp)
//  10  the direction a player faces, from two angles (src/player_interaction.cpp)
//  11  a direction's two angles (src/quaternion_and_segment_math.cpp)
//  12  a unit's aim turned toward the direction it wants (src/unit_object_type.cpp)
//  13  the angle a rigid body turned in a physics step (src/havok_mean_velocity_integration.cpp);
//     23 and 24 the same for two other kinds of motion (src/havok_motion_accessors.cpp,
//     src/havok_sphere_solver_results.cpp)
//  14  a player's movement held to full speed (src/player_interaction.cpp)
//  15-22  a direction from two angles, in the other places that write it out: the
//     shared header, the fog (src/cluster_sky_fog.cpp), a projectile's aim
//     (src/projectiles.cpp), two cameras (src/camera_director_and_spectator.cpp, 23d030.cpp),
//     src/render_lights_shadows_sky.cpp, a player's controls (src/simulation_control_packets.cpp) and
//     a sound's place (src/recorded_animation_legacy_fields.cpp)
//  25  a unit's aim held to the limits of its seat (src/unit_object_type.cpp)
//  26  the nearest points of two edges of touching bodies (src/havok_segment_closest_points.cpp)
//  27  the corner a triangle loses to an edge there (src/havok_convex_triangle_tests.cpp)
//  28  the cells a box and a sphere touch in a tree's grid (src/havok_surface_tree_queries.cpp)
//  29  the squad an actor chooses to go to (src/actor_behavior_patrol.cpp)
//  30  the root of a sum of products: the shared header's two sums and a float
//     root, as port/compat/math.h reads them (include/real_math_types.h)
//  31  a path round an obstacle: the lengths of four functions of
//     src/path_obstacles_and_smoothing.cpp and the choice between two corners
//  32  a script function's result: the word stored for the caller, of which a
//     function sets as many bytes as its type has (src/hs_script_execution.cpp, with
//     src/hs_evaluation.cpp as a second object, 132)
//  33  two rotations' product and a vector turned by one, as every moving
//     body's step uses them (src/havok_quaternion_product.cpp, src/havok_quaternion_rotation.cpp)
//  34  a rotation set from a matrix: the trace, the root and the scale stay
//     unrounded up to the four results (src/havok_quaternion_from_rotation.cpp)
//  35  a body's speed from the surfaces under it: each surface's root goes
//     into the sum unrounded, and two roots are held against 0.0001 before
//     they are rounded (src/havok_components.cpp)
//  36  a power of two (src/sound_speaker_gains.cpp): the Linux and the Windows
//     program ask the same library function for it (the compile command names
//     exp2 as no builtin, port/probe.py); no console's number
// 22 and 28 wait for the source change they test: console_results_test.py leaves them out.
// 6, 7, 10 to 12, 14 to 22, 25 and 30 rest on math.h: a root, a sine or a cosine stays
// in double until the source line stores it, as on the console's float unit.
// The console's numbers come from its processor's rules and from the order of
// the calls in the matched code; nothing here reads the player's executable.

#if PORT_RESULT_TEST == 1
#include "../../src/sound_dsp_fixed_point.cpp"
#elif PORT_RESULT_TEST == 2
#include "../../src/camera_effects.cpp"
#elif PORT_RESULT_TEST == 3
#include "../../src/view_projection_and_weather.cpp"
#elif PORT_RESULT_TEST == 5
#include "../../src/ai_clumps.cpp"
#elif PORT_RESULT_TEST == 6
#include "../../src/render_light_setup.cpp"
#elif PORT_RESULT_TEST == 7
#include "../../src/polygon_clip_and_projection.cpp"
#include "../../include/normalize3d.h"
#include "../../include/point2f_normalize.h"
#include "../../include/vector_magnitudes.h"
#elif PORT_RESULT_TEST == 8
#include "../../src/particle_spawning.cpp"
#elif PORT_RESULT_TEST == 9
#include "../../src/havok_sweep_box_bounds.cpp"
#elif PORT_RESULT_TEST == 10 || PORT_RESULT_TEST == 14
#include "../../src/player_interaction.cpp"
#elif PORT_RESULT_TEST == 11
#include "../../src/quaternion_and_segment_math.cpp"
#elif PORT_RESULT_TEST == 12 || PORT_RESULT_TEST == 25
#include "../../src/unit_object_type.cpp"
#include "../../src/clamped_arccosine.cpp"
#include "../../src/unit_turn_motion.cpp"
#elif PORT_RESULT_TEST == 13
#include "../../src/havok_mean_velocity_integration.cpp"
#elif PORT_RESULT_TEST == 23
#include "../../src/havok_motion_accessors.cpp"
#elif PORT_RESULT_TEST == 24
#include "../../src/havok_sphere_solver_results.cpp"
#elif PORT_RESULT_TEST == 26
#include "../../src/havok_segment_closest_points.cpp"
#include <string.h>
typedef float real; /* the file names no types of the game */
#elif PORT_RESULT_TEST == 27
#include "../../src/havok_convex_triangle_tests.cpp"
#include <string.h>
typedef float real; /* the file names no types of the game */
#elif PORT_RESULT_TEST == 28
#include "../../src/havok_surface_tree_queries.cpp"
#include <string.h>
typedef float real; /* the file names no types of the game */
#elif PORT_RESULT_TEST == 29
#include "../../src/actor_behavior_patrol.cpp"
#include <string.h>
#elif PORT_RESULT_TEST == 30
#include "../../include/base_definitions.h"
#include "../../include/real_math_types.h"
#include <math.h>
#include <string.h>
#elif PORT_RESULT_TEST == 31
#include "../../src/path_obstacles_and_smoothing.cpp"
#include <string.h>
#elif PORT_RESULT_TEST == 32
#include "../../src/hs_script_execution.cpp"
#include <string.h>
#elif PORT_RESULT_TEST == 132
#include "../../src/hs_evaluation.cpp"
#elif PORT_RESULT_TEST == 33
#include "../../include/base_definitions.h"
#include "../../src/havok_quaternion_product.cpp"
#include "../../src/havok_quaternion_rotation.cpp"
#include <string.h>
#elif PORT_RESULT_TEST == 34
#include "../../src/havok_quaternion_from_rotation.cpp"
#include <string.h>
#elif PORT_RESULT_TEST == 35
#include "../../src/havok_components.cpp"
#include <string.h>
#elif PORT_RESULT_TEST == 36
#include "../../src/sound_speaker_gains.cpp"
#include <string.h>
#elif PORT_RESULT_TEST == 136
/* the second object of part 36: the two library functions a power of two could
   ask, each counting its calls (in a file of their own, so that the compiler
   sees only their names where the game's file calls them) */
extern "C" {
double __cdecl exp(double x);
double __cdecl log(double x);
int port_powers, port_powers_of_two, port_exp2s;
double __cdecl pow(double x, double y)
{
	port_powers++;
	port_powers_of_two += x == 2.0;
	return exp(y * log(x));
}
double __cdecl exp2(double x)
{
	port_exp2s++;
	return exp(x * log(2.0));
}
}
#elif PORT_RESULT_TEST == 15
#include "../../include/base_definitions.h"
#include "../../include/real_math_types.h"
#include <math.h>
#include <string.h>
#include "../../include/vector_angles.h"
#elif PORT_RESULT_TEST == 16
#include "../../src/cluster_sky_fog.cpp"
#elif PORT_RESULT_TEST == 17
#include "../../src/projectiles.cpp"
#elif PORT_RESULT_TEST == 18
#include "../../src/camera_director_and_spectator.cpp"
#elif PORT_RESULT_TEST == 19
#include "../../src/camera_free_and_orbit.cpp"
#elif PORT_RESULT_TEST == 20
#include "../../src/render_lights_shadows_sky.cpp"
#elif PORT_RESULT_TEST == 21
#include "../../src/simulation_control_packets.cpp"
#elif PORT_RESULT_TEST == 22
#include "../../src/recorded_animation_legacy_fields.cpp"
#include <string.h>
typedef vec3 vector3f; /* the file's own name for it */
#else
#include "../../src/motion_smoothing.cpp"
#endif

#if PORT_RESULT_TEST != 132 && PORT_RESULT_TEST != 136 /* a part's second object has no test of its own */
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
		wrong += sound_dsp_encode_fixed24(value[i]) != console[i];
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
s_game_speed *g_camera_effects_globals = &port_speed;
s_speed_table *g_rumble_state = &port_table;
s_random_globals *g_random_seeds = &port_random;
transform4x3f *g_real_math_identity_matrix4x3 = &port_identity;

void matrix4x3_from_euler_angles(real a, real b, real c, transform4x3f *)
{
	port_angles[0] = a;
	port_angles[1] = b;
	port_angles[2] = c;
}

int __fastcall matrix4x3_concatenate(transform4x3f const *, transform4x3f const *shake, transform4x3f *)
{
	port_offset = shake->position;
	return 0;
}

static void port_test(void)
{
	transform4x3f matrix = port_identity;
	bool angles = true, offsets = true;

	port_speed.flags = 1;
	*(real *)&port_speed.shake_strength = 1.0f;
	port_speed.angles[0] = port_speed.angles[1] = port_speed.angles[2] = 1.0f;
	port_speed.point.x = port_speed.point.y = port_speed.point.z = 1.0f;
	port_random.seed = port_seed = 277;
	for (int i = 0; i < 100; i++)
	{
		camera_effects_apply_motion(0, &matrix);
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
s_random_globals *g_random_seeds = &port_random;
s_tag_instance *g_tag_instances = port_tags;
transform4x3f *g_real_math_identity_matrix4x3 = &port_identity;

/* what the file's start-up line reads and the function below calls */
extern real const g_view_fallback_horizontal_fov = 1.0f;
s_frame_storage g_frame_storage;
s_render_frame_parameters g_frame_parameters;

void point2f_set(point2f *point, real x, real y)
{
	point->x = x;
	point->y = y;
}

void matrix4x3_invert(transform4x3f const *, transform4x3f *) {}
int __fastcall matrix4x3_concatenate(transform4x3f const *, transform4x3f const *, transform4x3f *) { return 0; }

/* the first call for a view draws its four points; with no depth
   to fill (every bound 0) it ends soon after */
static void port_test(void)
{
	bool same = true;

	port_tags[1].bytes = port_definition;
	g_frame_storage.tag_index = 1;
	for (int i = 0; i < 100; i++)
	{
		port_random.seed = port_seed = 277 + i;
		g_layered_fog_view_states[0].initialized = false;
		layered_fog_update();
		for (int j = 0; j < 4; j++)
		{
			point2f const *point = &g_layered_fog_view_states[0].points[j];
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
s_record_pool *g_object_headers = &port_objects;
s_object_masks_storage g_object_masks_storage;
s_record_pool *g_clumps = &port_clumps;
s_match_globals *g_loaded_level_section = &port_map;

/* the clump's list of props is empty: nothing to sort */
extern "C" void __cdecl port_qsort(void *, size_t, size_t, int (__cdecl *)(void const *, void const *))
{
}

/* one object, in no cluster (index -1) */
s_object *object_advance_walk(s_object_table_cursor *iterator)
{
	if (port_given)
		return NULL;
	port_given = 1;
	iterator->object_index = 0x10000;
	return (s_object *)&port_object;
}

s_object *object_try_get(long, dword)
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
		clump_update_prop_list(0);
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
	port_normal(vector3f_normalize_get_length, "a vector made unit length");
}
#else
static real port_or(vector3f *v) { static vector3f const fallback = { 0.0f, 0.0f, 0.0f }; return vector3f_normalize_or_default(v, &fallback); }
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
s_random_globals *g_random_seeds = &port_random;
s_record_pool *g_particle_pool = &port_particles;

/* the particle's own definition has no systems of its own */
class c_port_definition : public c_particle_child_systems
{
public:
	void particle_get_impact_effect_group() {}
	void particle_get_impact_effect_index() {}
	void particle_expiration_tag_class() {}
	void particle_expiration_effect_tag() {}
	void particle_spawn_tag_class() {}
	void particle_spawn_effect_tag() {}
	long particle_count_attached_systems() { return 0; }
	s_effect_particle_system_definition *particle_point_child_system_definition(word) { return 0; }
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
	static s_particle_spawn_inputs state;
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
	static __m128 port_sweep[sizeof(c_havok_axis_sweep) / 16 + 1];
	c_havok_axis_sweep *sweep = (c_havok_axis_sweep *)port_sweep;
	static s_havok_sweep_endpoint ends[3][2];
	s_havok_sweep_box element;
	s_havok_sweep_bounds bounds;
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
		sweep->havok_sweep_get_box_bounds(&element, &bounds);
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
s_record_pool *g_player_records = &port_players;
s_record_pool *g_object_headers = &port_objects;

#if PORT_RESULT_TEST == 14
static vector3f port_ahead = { 1.0f, 0.0f, 0.0f };
vector3f *g_real_math_forward3d = &port_ahead;
byte player_is_walking(long) { return 1; }
real vector3f_normalize_get_length(vector3f *) { return 1.0f; }
void unit_snap_facing_to_axis(vector3f const *, vector3f const *direction, vector3f const *, bool, vector3f *result, short *) { *result = *direction; }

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
		player_align_facing_to_movement(0, &port_ahead, &movement, &facing, &held);
		wrong += memcmp(&held, &sticks[i][2], 8) != 0;
	}
	printf("%d of 6 movements otherwise than the console's\n", wrong);
	port_check(!wrong, "a player's movement held to full speed");
}
#else
/* the unit's controls as the function hands them on: the direction at 0x34 */
byte player_is_walking(long) { return 0; }
void unit_control_state_set_defaults(s_unit_control_input *) {}
void unit_apply_control_state(long, void *control) { port_facing = *(vector3f *)((byte *)control + 0x34); }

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
		player_apply_action_to_unit(0, 0, input);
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
		vector3f_get_yaw_and_pitch(&angles, (vector3f const *)directions[i]);
		wrong += memcmp(&angles.j, &directions[i][3], 4) != 0;
	}
	printf("%d of 6 angles otherwise than the console's\n", wrong);
	port_check(!wrong, "a direction's angle above the horizon");
}

#elif PORT_RESULT_TEST == 12 || PORT_RESULT_TEST == 25
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v)
{
	angles->i = (real)atan2(v->j, v->i);
	angles->j = (real)atan2(v->k, sqrt(v->j * v->j + v->i * v->i));
	return angles;
}

real vector3f_normalize_get_length(vector3f *v)
{
	real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
	real inverse = 1.0f / length;

	v->i *= inverse;
	v->j *= inverse;
	v->k *= inverse;
	return length;
}

#if PORT_RESULT_TEST == 25
s_record_pool *g_object_headers;
static point3f port_origin;
point3f *g_real_math_origin3d = &port_origin;
static real const *port_given; /* the frame's forward and up, the limits, the direction */

void object_get_facing_in_world(long, vector3f *forward, vector3f *up)
{
	memcpy(forward, port_given, 12);
	memcpy(up, port_given + 3, 12);
}

void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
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
	g_object_headers = &pool;
	unit->animation_control_offset = 0x360;
	state[0] = 0x20;
	for (int i = 0; i < 6; i++)
	{
		vector3f direction;
		port_given = (real const *)clamps[i].given;
		memcpy(state + 4, port_given + 6, 16);
		memcpy(&direction, port_given + 10, 12);
		wrong += !unit_clamp_aim_direction(0, &direction, false) || memcmp(&direction, clamps[i].after, 12) != 0;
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
		unit_turn_direction_within_limits(NULL, &after[0], (vector3f const *)&turns[i].given[3], 1.0f / 30.0f, &after[1], limits, 3.0f, 20.0f);
		wrong += memcmp(after, turns[i].after, sizeof(after)) != 0;
	}
	printf("%d of %d turns otherwise than the console's\n", wrong, count);
	port_check(!wrong, "a unit's aim turned toward the direction it wants");
}
#endif

#elif PORT_RESULT_TEST == 13 || PORT_RESULT_TEST == 23 || PORT_RESULT_TEST == 24
unsigned long const g_havok_motion_xyz_mask[4] = { 0xffffffff, 0xffffffff, 0xffffffff, 0 };
void c_havok_rotation_quaternion::havok_quaternion_multiply(c_havok_rotation_quaternion const &, c_havok_rotation_quaternion const &) { vector = _mm_setzero_ps(); }
void s_havok_rotation_quaternion::havok_quaternion_normalize() {}
void s_havok_motion_rotation_matrix::havok_rotation_from_quaternion(__m128 const *) {}
void s_havok_quaternion_rotated_vector::havok_quaternion_rotate_vector(s_havok_quaternion const &, s_havok_quaternion_rotated_vector const &) { v = _mm_setzero_ps(); }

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
	typedef c_havok_mean_velocity_motion port_kind;
	s_havok_solver_motion_result result;
#elif PORT_RESULT_TEST == 23
	typedef c_havok_keyframed_motion port_kind;
#else
	typedef c_havok_sphere_motion port_kind;
#endif
	static __m128 port_motion[sizeof(port_kind) / 16 + 1];
	port_kind *motion = (port_kind *)port_motion;
	real step = 1.0f / 30.0f;
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		memset(port_motion, 0, sizeof(port_motion));
		memcpy(&motion->sweep_radius, &steps[i][0], 4);
#if PORT_RESULT_TEST == 13
		memset(&result, 0, sizeof(result));
		for (int j = 0; j < 3; j++)
			((real *)&motion->transform_rotation)[j * 5] = 1.0f;
		memcpy(&result.angular_velocity, &steps[i][1], 12);
		motion->havok_mean_velocity_motion_advance(&step, 1.0f, &result);
#elif PORT_RESULT_TEST == 23
		memcpy(&motion->world_angular_velocity, &steps[i][1], 12);
		motion->port_kind::integrate((s_havok_motion_step const *)&step);
#else
		memcpy(&motion->saved_50, &steps[i][1], 12);
		motion->port_kind::interpolate(1.0f, step);
#endif
		wrong += memcmp((real *)&motion->previous_centre_and_sweep + 3, &steps[i][4], 4) != 0;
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
		s_havok_segment_closest_points closest;
		memset(given, 0, sizeof(given));
		for (int j = 0; j < 4; j++)
			memcpy(&given[j], &pairs[i].given[3 * j], 12);
		int flags = havok_segments_find_closest_points(&given[0], &given[1], &given[2], &given[3], &closest);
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
		static __m128 port_search[sizeof(c_havok_convex_feature_reducer) / 16 + 1];
		c_havok_convex_feature_reducer *search = (c_havok_convex_feature_reducer *)port_search;
		s_havok_search_segment segment;
		s_havok_triangle_with_sources triangle, before;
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
		search->havok_convex_reduce_segment_triangle(&segment, &triangle, &ends, &corners, s_havok_triangle_plane_priority(false), 1);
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
		c_havok_tree_bounds_query *box = (c_havok_tree_bounds_query *)port_box;
		c_havok_tree_sphere_query *sphere = (c_havok_tree_sphere_query *)port_sphere;
		s_query_bounds bounds;
		__m128 centre;
		memset(&bounds, 0, sizeof(bounds));
		memset(&centre, 0, sizeof(centre));
		memcpy(port_tree, boxes[i].grid, 16);
		memcpy(&bounds.minimum, &boxes[i].bounds[0], 12);
		memcpy(&bounds.maximum, &boxes[i].bounds[3], 12);
		memcpy(&centre, &boxes[i].bounds[0], 12);
		box->havok_tree_query_bounds(port_tree, &bounds, 0);
		sphere->havok_tree_query_sphere(port_tree, &centre, 0);
		wrong += memcmp(box->upper, &boxes[i].cells[0], 12) != 0 || memcmp(box->lower, &boxes[i].cells[3], 12) != 0;
		wrong += memcmp(sphere->centre, &boxes[i].cells[3], 12) != 0;
	}
	printf("%d of 12 places in other cells than on the console\n", wrong);
	port_check(!wrong, "the cells a box and a sphere touch");
}

#elif PORT_RESULT_TEST == 29
/* the game's pool of actors and its scenario */
s_record_pool *g_actors;
s_palette_source_globals *g_scenario;

/* two squads of one encounter, in turn */
static int port_squad;
void squad_begin_area_search(s_squad_iterator *iterator, short, short, short)
{
	memset(iterator, 0, sizeof(*iterator));
	port_squad = 0;
}
short squad_find_next_area(s_squad_iterator *iterator)
{
	*(short *)(iterator->area_search + 2) = (short)port_squad;
	return port_squad < 2 ? (short)port_squad++ : (short)NONE;
}
bool path_node_point_to_world(short, point3f const *, point3f *) { return false; }

static void port_test(void)
{
	/* the first squad's place is far ahead of the actor, the second's near
	   it and a little aside: the console measures the turn to each by a
	   direction of unit length, so the near one wins */
	static real const places[2][3] = { { 5.0f, 0.0f, 0.0f }, { 1.0f, 0.2f, 0.0f } };
	static byte squads[2 * 0x88], encounter[0x38], scenario[0x200], pool[sizeof(*g_actors)];
	static s_actor_view actor;
	byte *at = squads;
	s_squad_choice choice = { 0, NONE, NONE };

	memcpy(encounter + 0x34, &at, 4);
	at = encounter;
	memcpy(scenario + 0x16c, &at, 4);
	for (int i = 0; i < 2; i++)
	{
		s_path_node_position *target = (s_path_node_position *)(squads + i * 0x88 + 0x24);
		memcpy(&target->point, places[i], 12);
		target->output_index = NONE;
	}
	memcpy(&g_scenario, &(at = scenario), 4);
	memcpy(&g_actors, &(at = pool), 4);
	at = (byte *)&actor;
	memcpy(&g_actors->data, &at, 4);
	actor.forward.i = 1.0f;
	bool found = actor_patrol_select_destination(0, &choice);
	printf("the actor chooses squad %d (the console 1)\n", choice.area_index);
	port_check(found && choice.area_index == 1 && choice.tried == 2, "the squad an actor goes to");
}

#elif PORT_RESULT_TEST == 30
/* sixteen reals, and what the console's compiler makes of the five roots
   below: every product and sum under a root unrounded, and a root's result
   unrounded until it is stored */
static unsigned long const port_roots[][21] =
{
	{ 0xbf758dc8, 0xbf77870c, 0x3db0c420, 0x3e8a2448, 0x3f51ef62, 0xbf466b6e, 0xbc06b280, 0x3dc60970,
	  0x3e44d020, 0x3f112068, 0xbf6b9838, 0x3ef9a704, 0x3f6e7e90, 0xbf5a4840, 0x3ecc65c0, 0xbda2a2a0,
	  0x3faeae84, 0x3fd94682, 0x3e5c7a8f, 0x3eaca7bb, 0x3f4ab4b3 },
	{ 0xbe540078, 0x3f6b465e, 0xbe404168, 0x3f67d0b4, 0x3f7cc368, 0x3ea7a11c, 0xbe1de8f0, 0xb91e2000,
	  0xbed9d1f4, 0xbe1d13a8, 0x3eb386c0, 0xbf307c0a, 0xbf528cd8, 0x3f349340, 0xbec0f5bc, 0xbf7c613e,
	  0x3f75e9db, 0x400a226c, 0x3ee7b039, 0xbf2bac37, 0x3f6c44f1 },
	{ 0xbd98ea60, 0xbed55260, 0x3e1578c8, 0x3f6caf8a, 0xbf7814ec, 0x3f0f3c12, 0xbeca7f8c, 0xbeb72850,
	  0x3f68f42e, 0x3dbfce60, 0x3eab46c0, 0x3ea0bb60, 0x3e7cc1a8, 0xbf2d70b8, 0x3f5bae4c, 0x3f08eb9e,
	  0x3ee53e9e, 0x40067f57, 0x3f870150, 0x3ea33afa, 0x3fb183eb },
	{ 0xbdafda80, 0x3ee71898, 0xbeac43b4, 0x3ed9c154, 0x3e1bc1a0, 0x3f05d91e, 0xbdea8b40, 0xbf168ba8,
	  0xbdb05420, 0x3eaffd18, 0x3d2c1c60, 0x3f3ed2b4, 0xbe5dfeb8, 0x3f59edd8, 0x3ef810bc, 0xbf36dbbc,
	  0x3f11c8fe, 0x3ffb5b65, 0x3f1af30b, 0x3f403238, 0x3f91b5cb },
	{ 0x3ebd9fa4, 0xbe996e64, 0xbe912cfc, 0x3f161610, 0x3f17dd64, 0xbf25d64e, 0xbf431524, 0xbe447978,
	  0x3f3fc4f2, 0x3ee4d6a4, 0x3d92c4b0, 0xbf012b00, 0xbe5d4c78, 0x3f3d70f0, 0x3f206d56, 0xbe834a9c,
	  0x3f0ded92, 0x40038530, 0x3f8af718, 0xbf033866, 0x3fa6094b },
	{ 0x3f2a2e1c, 0x3ec4dcb0, 0x3d67a460, 0x3f4a81c0, 0x3e867814, 0x3f572fd0, 0xbe6dc3d8, 0x3f1105b2,
	  0x3f268c90, 0xbf4e9de0, 0x3e708738, 0x3e635a48, 0xbf467fe6, 0x3e216a40, 0x3f473738, 0xbf50df1a,
	  0x3f4520d4, 0x400a5eb7, 0x3f64b2fd, 0x3e4caba5, 0x3fa1c4f9 },
	{ 0xbee4ece0, 0x3f0f5eea, 0x3eec14e0, 0xbe7ca928, 0xbf23e9aa, 0xbedf2518, 0x3f433520, 0xbe5d35d0,
	  0x3f0cf658, 0x3edf09ec, 0xbf51a892, 0x3ef392dc, 0x3f2f43fc, 0x3df365c0, 0xbf12bffe, 0x3f4e88e4,
	  0x3f5a2708, 0x3ff13264, 0x3f770d53, 0x3ec359c9, 0x3fb83507 },
	{ 0xbe4ccf58, 0xbf17037c, 0x3eb72808, 0x3f2443f6, 0x3f7ff64a, 0xbf7e1b60, 0x3ea1ee3c, 0xbf74c5d4,
	  0xbe97a774, 0xbf480a2c, 0x3cb66ec0, 0x3f531f90, 0x3f78c284, 0xbec82d30, 0xbea43c98, 0x3f5c24a8,
	  0x3f37e256, 0x3fdafadb, 0x3f865e29, 0x3f51473e, 0x3f7468d8 }
};

static void port_test(void)
{
	int wrong = 0, rounded_wrong = 0;

	for (int i = 0; i < 8; i++)
	{
		real in[16], out[5];

		memcpy(in, port_roots[i], sizeof(in));
		out[0] = (real)sqrt(length_sq3f((vector3f const *)in));
		out[1] = (real)sqrt(dot3f((vector3f const *)in, (vector3f const *)(in + 3)) + 4.0f);
		out[2] = sqrtf(length_sq3f((vector3f const *)(in + 6)));
		out[3] = sqrtf(in[9] * in[10] + 1.0f) * in[11];
		out[4] = 1.0f / sqrtf(in[12] * in[12] + in[13] * in[13]);
		wrong += memcmp(out, &port_roots[i][16], sizeof(out)) != 0;

		/* a sum kept in a named real ahead of its root stays as the source
		   says, one rounded step at a time (0x12ad30 has the console's one
		   such root of a length) */
		real volatile first = in[0] * in[0], second = in[1] * in[1], third = in[2] * in[2];
		real volatile both = first + second;
		real volatile all = both + third;
		real sum = length_sq3f((vector3f const *)in);
		real root = (real)sqrt(sum), plain = (real)(sqrt)((double)all);
		rounded_wrong += memcmp(&root, &plain, 4) != 0;
	}
	printf("%d of 8 rows of roots otherwise than the console's\n", wrong);
	port_check(!wrong, "the root of a sum of products");
	port_check(!rounded_wrong, "a sum in a named real is rounded before its root");
}

#elif PORT_RESULT_TEST == 31
/* sixteen reals, and the thirteen words the console's own code of four
   functions of the obstacle paths makes of them in the calls below. The
   console adds the two squares of a length on its float unit and takes the
   root of the unrounded sum; where a direction has just been taken from two
   points it squares the second part by the difference it still holds
   unrounded; and it compares two sums of roots it never rounds. */
static unsigned long const port_paths[][29] =
{
	{ 0xc0af67e9, 0xbe5bb4c1, 0xbf4beeb2, 0x3e1e756e, 0xc0dfe279, 0xbf892c4b, 0xbee45671, 0xc0d036ab,
	  0x40d5170e, 0x3f073d23, 0xbf219e05, 0xbe624785, 0xbed34648, 0xbf9e10e7, 0x3f9cc00d, 0x3ee39b9c,
	  0xc11a467e, 0x409f81b9, 0xbf4f891a, 0x3e9276b4, 0xc080d375, 0xc00d2c1e, 0x3f800000, 0x3f800000,
	  0xba51a200, 0xbf7ffffb, 0x3ed3676f, 0xbf6928af, 0x3f81c238 },
	{ 0x3e46c4c8, 0x3e3b0538, 0xc02e0b2b, 0x3e619a90, 0x40c67b2c, 0xc0972bb7, 0xbf57a1fe, 0x3f36a001,
	  0x3fe66615, 0x3eadca02, 0x3e7ffb25, 0x3e287b8f, 0xbeda1623, 0xbf02d9bb, 0xc07c6142, 0xbf56f0da,
	  0x40c6c241, 0xc081b367, 0xc02df4a7, 0x3e0ab87a, 0x3fa3deb2, 0x3e2ca319, 0x40000000, 0x3f800000,
	  0xbea2823d, 0xbf72c341, 0xbf72cb58, 0xbea251dd, 0x3f5af315 },
	{ 0xc02ecefd, 0x3eacce35, 0x3e5ea630, 0xbf45bcdd, 0xbe0ccc01, 0xbe271454, 0xbf489da3, 0xbe540bee,
	  0x4073d18a, 0x40bfc63f, 0xbfdd6b6a, 0x3ec8651c, 0x3e31f038, 0xbe795d98, 0x3ef4da27, 0x3fe90c07,
	  0xc0cccf86, 0x3fae8261, 0x3c7526f0, 0x3f364af1, 0xc061acad, 0x3f22fc63, 0x3f800000, 0x40000000,
	  0x3f6d4643, 0xbec0378e, 0x3f777607, 0xbe83225a, 0x40002cb5 },
	{ 0xbf499f67, 0xbf767c2f, 0xbfb8583a, 0xc027dd77, 0xbfbba9ab, 0xbff0818e, 0x40b290ed, 0x40e43fc8,
	  0xc0f86474, 0x40c0dab9, 0xbf1fc7f4, 0xbe091436, 0xbf02e062, 0x3f670152, 0x3fdcc7f1, 0x3fa99e61,
	  0x40805cde, 0x40a46c6f, 0xbe656080, 0xbfdde4a2, 0x3cbe9a80, 0x3f8cc594, 0x3f800000, 0x40000000,
	  0x3ebf193c, 0x3f6d800c, 0xbe28a1b8, 0x3f7c813f, 0x3f807252 },
	{ 0x3e7db71c, 0xbe135d01, 0xbe680c88, 0x3ee5bea1, 0xbf943810, 0x3e46fc8f, 0xc0524eea, 0xbe93c621,
	  0xbf343f89, 0xc0b435eb, 0x4060c5a2, 0x3e0ee5bf, 0x40bb9e28, 0x3e4342b3, 0x3e16fb4f, 0xbfff211a,
	  0xbf389ec3, 0x3f0b40be, 0xbf8d9f68, 0x3fc62006, 0x401179bc, 0xc02b2396, 0x3f800000, 0x40000000,
	  0x3f7ff944, 0xbc6ae57a, 0x3f7f9270, 0x3d6cbf7e, 0x401666b5 }
};

/* three functions of other files that the game's file only names; the first
   is the game's own, the other two are not reached with a result that the
   rows below depend on */
inline void point2f_set(point2f *point, real x, real y) { point->x = x; point->y = y; }
real normalize2d(point2f *v) { return 1.0f; }
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b) { return 0.25f; }

static s_obstacle_list port_obstacles;

static void port_test(void)
{
	int wrong = 0, rows = sizeof(port_paths) / sizeof(port_paths[0]);

	for (int i = 0; i < rows; i++)
	{
		real in[16], out[13];

		memcpy(in, port_paths[i], sizeof(in));
		memset(out, 0, sizeof(out));
		/* a point beside two others */
		path_corner_build_waypoint((point2f const *)&in[0], (point2f const *)&in[4], (point2f const *)&in[6], in[8], (point2f *)&out[0]);
		/* a tangent to a circle, and the point when it lies inside it */
		path_corner_get_tangent_point((point2f const *)&in[0], (point2f const *)&in[2], in[9] * 0.25f, false, (point2f *)&out[2]);
		path_corner_get_tangent_point((point2f const *)&in[0], (point2f const *)&in[2], 4.0f, true, (point2f *)&out[4]);
		/* which corner is the better way round: any five points, and two
		   corners that mirror each other, where only the unrounded
		   differences decide */
		out[6] = path_is_left_corner_preferred((point2f const *)&in[0], (point2f const *)&in[2], (point2f const *)&in[4],
			(point2f const *)&in[6], (point2f const *)&in[10]) ? 1.0f : 2.0f;
		point2f origin = { in[0], 0.0f }, endpoint = { in[1], 0.0f }, first = { in[2], in[3] };
		point2f second = { in[2], 0.0f - in[3] }, target = { in[4], 0.0f };
		out[7] = path_is_left_corner_preferred(&origin, &endpoint, &first, &second, &target) ? 1.0f : 2.0f;
		/* the directions that pass an obstacle */
		port_obstacles.count = 1;
		port_obstacles.obstacles[0].center.x = in[12];
		port_obstacles.obstacles[0].center.y = in[13];
		port_obstacles.obstacles[0].radius = in[14] * 0.125f;
		obstacle_tangent_directions((point2f const *)&in[10], &port_obstacles, 0, 0.0625f, (point2f *)&out[8],
			(point2f *)&out[10], &out[12]);
		wrong += memcmp(out, &port_paths[i][16], sizeof(out)) != 0;
	}
	printf("%d of %d rows of obstacle paths otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a path round an obstacle");
}

#elif PORT_RESULT_TEST == 32
/* One script thread and the three functions that hand back a truth value:
   the comparison of two numbers, the test for equality and the one that joins
   truth values. Each sets the low byte of a word and hands the word to the
   function that stores it for the caller (src/hs_evaluation.cpp, this part's
   second object). The console's code stores the other three bytes as its
   stack had them, so a second compiler, or the same one at another level,
   stores another word. In the game build that one function keeps as many
   bytes as the result's type has, by the game's own table of sizes, and every
   function's result goes through it. */
static s_record_pool port_threads, port_nodes;
s_record_pool *g_hs_expression_nodes = &port_nodes;
static byte port_scenario[0x240];
s_palette_source_globals *g_scenario = (s_palette_source_globals *)port_scenario;
static s_hs_script port_script;
static s_hs_builtin_signature port_definition;
static byte port_thread_memory[sizeof(s_hs_thread)];
static s_hs_expression port_node_memory[4];
static long port_values[2];
static long port_stored;

/* the two arguments of a comparison, worked out already */
long *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count, short const *parameter_types, bool initialize)
{
	return port_values;
}

/* leaves a pattern where the next call's locals will lie */
__attribute__((noinline)) static void port_soil_stack(void)
{
	byte volatile soil[512];

	for (int i = 0; i < 512; i++)
		soil[i] = 0xa5;
}

/* a caller's frame that waits for a word and, above it, the frame of a call:
   of function WHICH, or of script WHICH with FLAGS 2. The call's node wants
   the type WANTED; the node after its name is the first argument's, of the
   type ARGUMENT. */
static s_hs_frame *port_call(short which, short wanted, byte flags, short argument)
{
	s_hs_thread *thread = (s_hs_thread *)port_thread_memory;
	s_hs_frame *caller = &thread->stack;
	s_hs_frame *frame = (s_hs_frame *)((byte *)caller + 0x40);

	memset(port_thread_memory, 0, sizeof(port_thread_memory));
	memset(port_node_memory, 0, sizeof(port_node_memory));
	port_node_memory[0].value_type = which;
	port_node_memory[0].type = wanted;
	port_node_memory[0].flags = flags;
	port_node_memory[0].value = 1;
	*(long *)((byte *)&port_node_memory[1] + 8) = 2;
	port_node_memory[2].type = argument;
	caller->result = &port_stored;
	frame->next = caller;
	frame->expression_index = 0;
	thread->frame = frame;
	port_stored = 0x7fffffff;
	return frame;
}

static void port_test(void)
{
	int wrong = 0, calls = 0, shorter = 0, types = 0;

	port_threads.data = port_thread_memory;
	g_hs_threads = &port_threads;
	port_nodes.data = (byte *)port_node_memory;
	*(s_hs_script **)(port_scenario + 0x1bc) = &port_script;

	/* the three functions, each for a false and a true result */
	for (int truth = 0; truth < 2; truth++)
	{
		real numbers[2] = { 1.0f, truth ? 0.5f : 2.0f };
		long *slots;

		/* (> 1 0.5) and (> 1 2) */
		port_call(15, _hs_type_boolean, 0, _hs_type_real);
		memcpy(port_values, numbers, 8);
		port_soil_stack();
		hs_evaluate_numeric_comparison(15, 0, false);
		wrong += port_stored != truth;
		/* (= 7 7) and (= 7 8), as shorts: the words' upper halves differ */
		port_call(13, _hs_type_boolean, 0, _hs_type_short_integer);
		port_values[0] = 0x11110007;
		port_values[1] = 0x22220008 - truth;
		port_soil_stack();
		hs_evaluate_compare_typed_values(13, 0, false);
		wrong += port_stored != truth;
		/* (and true TRUTH): no expression is left to work out, TRUTH came back last */
		slots = (long *)((byte *)port_call(5, _hs_type_boolean, 0, _hs_type_boolean) + offsetof(s_hs_frame, local_values));
		slots[0] = NONE;
		slots[1] = truth;
		*(bool *)&slots[2] = true;
		port_soil_stack();
		hs_evaluate_and_or(5, 0, false);
		wrong += port_stored != truth;
		calls += 3;
	}
	printf("%d of %d truth values stored with bytes nobody set (the last word 0x%lx)\n", wrong, calls,
		(unsigned long)port_stored);
	port_check(!wrong, "a script's truth value is stored as a whole word");

	/* the storing function alone, for a function of each type and a script of each: a word with every byte set */
	wrong = 0;
	g_hs_functions_table[900] = &port_definition;
	for (short type = 0; type < 62; type++)
	{
		static const long words[2] = { (long)0xd6a5ff80, (long)0xd6a51234 };

		for (int i = 0; i < 2; i++)
		{
			long expected = g_hs_type_size_table[type] == 1 ? (byte)words[i] : g_hs_type_size_table[type] == 2 ? (short)words[i] : words[i];

			port_definition.return_type = type;
			port_call(900, type, 0, 0);
			hs_thread_return_value(0, words[i]);
			wrong += port_stored != expected;
			shorter += port_stored != words[i];
			/* a script's result was stored by a function before: it is handed on as it is */
			port_script.return_type = type;
			port_call(0, type, 2, 0);
			hs_thread_return_value(0, words[i]);
			wrong += port_stored != words[i];
		}
		types += g_hs_type_size_table[type] == 1 || g_hs_type_size_table[type] == 2;
	}
	printf("%d of 248 words stored otherwise than by their type's size; %d of 62 types have one or two bytes, "
		"and %d words were stored without the bytes above them\n", wrong, types, shorter);
	port_check(!wrong && shorter == 2 * types, "a function's result is stored by the size of its type");
}

#elif PORT_RESULT_TEST == 33
/* sixteen reals, a rotation of unit length made from the first four, and
   what the console's own code gives: the product of the second and third
   four as rotations, and the last three turned by the unit rotation. The
   console multiplies the two scalar parts on its float unit and subtracts
   from the unrounded product; the factor 2w^2 - 1 it rounds once. */
static unsigned long const port_turns[][27] =
{
	{ 0xbf9a2036, 0xbeca172b, 0x3f200a42, 0xbfbb166b, 0x3ea7c46a, 0xbe4efbf9, 0x401403e4, 0xbfae172b,
	  0x3e635723, 0x3ff62295, 0xc0a319dc, 0x40cd5809, 0xbfb7a902, 0xbf3cc49d, 0x402dd6c9, 0xc025dca4,
	  0xbf17a0f8, 0xbe46d0fe, 0x3e9d727d, 0xbf380e78, 0xbfcee218, 0xbfdd4b96, 0x41b39582, 0x40581222,
	  0xbfe41b67, 0xc01a7c3e, 0x3f7d2b59 },
	{ 0x3edab0a1, 0x4034a7e4, 0x3ea93322, 0xc02cb50a, 0x40a7c221, 0x3f8003df, 0x3e15a8d1, 0x3f5de9b7,
	  0x3ebc6ba6, 0xbe488726, 0xc018bc54, 0x3fcddc01, 0xc0b8add0, 0x3ee81b5b, 0x3f03284d, 0x3e593f88,
	  0x3ddde40b, 0x3f374ccb, 0x3dabad1c, 0xbf2f3c29, 0x40cc8c8c, 0x41600ea0, 0xc04e9d33, 0x3c1bbca1,
	  0xbe1288bc, 0x3eae6f8e, 0xc0b99879 },
	{ 0xbf6fe96c, 0xbfd96afb, 0xbfab35bc, 0xbf38b91f, 0x3fbef469, 0xc03b09d2, 0xbff0dea7, 0x3ed65068,
	  0x3ef0c6ea, 0xbf1e2b75, 0x3f8f8ce6, 0xbebaf8ce, 0xbe0b5190, 0x40682985, 0x3ea4eb1b, 0x3fcdd5f1,
	  0xbec2b3f4, 0xbf3072a1, 0xbf0af27b, 0xbe95e9fc, 0xc0993857, 0xbfdfecc7, 0x3fcdfba4, 0xbf0cb6a9,
	  0x3f8ae058, 0x3efdd7d7, 0x405c63bd },
	{ 0x3f662c65, 0x40bffa9d, 0x3f391cee, 0xc0ef8b0a, 0xbfcb3675, 0xbeb22da7, 0x3e134c2d, 0xbe3fffc7,
	  0xbe86ea8a, 0x3e0c69ff, 0xbf4b4b41, 0xbf473421, 0x3e9b8944, 0x3f04d943, 0x3f9814c9, 0xbe621bb8,
	  0x3dbe9337, 0x3f1ef393, 0x3d994447, 0xbf465534, 0x3fc54d02, 0xbf86db02, 0xbe8b7c76, 0xbde24b77,
	  0xbf70b33d, 0x3f4926b4, 0x3f05772b },
	{ 0xbfb08e48, 0x3f97390d, 0x3fa8a074, 0xbfd0356d, 0x3f2df4bc, 0xbe325a1b, 0xc0f16056, 0xbe79166d,
	  0x3f9191b5, 0xbe7744f7, 0xbe2e048e, 0xbfca3f8b, 0xbe4f35d4, 0x4054333f, 0xbe5817bb, 0xc051b466,
	  0xbefed6df, 0x3eda4623, 0x3ef36508, 0xbf164372, 0xc049191f, 0xc1021022, 0x413fe67c, 0xbfdb2e2f,
	  0x3f1c82d8, 0x3ed255dc, 0x404fbdfc },
	{ 0x3f0cd375, 0x3f0326ec, 0x3ffae3d5, 0xc0dba3a0, 0x3eca1f92, 0xbe1543e3, 0xbf974fe0, 0x3f5f8b09,
	  0xbf525733, 0xc058a7a6, 0xbf05253f, 0x4014878f, 0x402feaf9, 0x3f2b2bd6, 0x406e8e94, 0x3fa23cd2,
	  0x3d9cf64a, 0x3d922dfd, 0x3e8bd194, 0xbf74ce46, 0xc06e8b40, 0xc00788c4, 0xc094ebaa, 0x3f9f0e2a,
	  0x4014202f, 0xbe1c7798, 0x40820c88 }
};

static void port_test(void)
{
	int wrong = 0, rows = sizeof(port_turns) / sizeof(port_turns[0]);

	for (int i = 0; i < rows; i++)
	{
		__attribute__((aligned(16))) c_havok_rotation_quaternion a, b, c;
		__attribute__((aligned(16))) s_havok_quaternion r;
		__attribute__((aligned(16))) s_havok_quaternion_rotated_vector v, w;
		float out[7];

		memcpy(&a, &port_turns[i][4], 16);
		memcpy(&b, &port_turns[i][8], 16);
		c.havok_quaternion_multiply(a, b);
		memcpy(out, &c, 16);
		memcpy(&r, &port_turns[i][16], 16);
		memcpy(&v, &port_turns[i][12], 16);
		w.havok_quaternion_rotate_vector(r, v);
		memcpy(out + 4, &w, 12);
		wrong += memcmp(out, &port_turns[i][20], sizeof(out)) != 0;
	}
	printf("%d of %d rows of rotations otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a rotation's product and a vector it turns");
}

#elif PORT_RESULT_TEST == 34
/* sixteen reals and what the console's own code makes of them, four
   rotations of four reals each: of the first twelve reals as a matrix, of
   the same an eighth as large, of those with a diagonal above nought, and
   of a matrix with one large term on its diagonal. The console keeps the
   trace, the root and the scale on its float unit and rounds each of the
   four results once. */
static unsigned long const port_matrices[][32] =
{
	{ 0x3e05391c, 0x400b0c42, 0xbee8f7b1, 0xbf7ef29b, 0xbe189a04, 0xc08a33e4, 0x3ef73f48, 0x3eb31970,
	  0x3fe57ff1, 0x3fe7f7d3, 0xc07e61b4, 0xbeec42e2, 0xbe498b83, 0x3f2ce1b0, 0xbe96b994, 0x3e4fc291,
	  0x3fc4778a, 0x3ea8c116, 0x3e5f26f2, 0xbe5db779, 0x3f376673, 0x3db4c70b, 0x3d6f0d15, 0xbd6d836e,
	  0xbcddb779, 0x3d3b775f, 0x3d419c0d, 0x3fc4778a, 0xbf00704a, 0xbd9632a2, 0xbf28d06f, 0x3f144af9 },
	{ 0xc076715a, 0x3f92af19, 0x3e03f58a, 0x40cd601d, 0xbf747a17, 0xc02ad1b0, 0xbf1f9835, 0x3e6dd726,
	  0xc0f50258, 0x40d4ef13, 0x3e137834, 0x3ff1574c, 0xc074fabe, 0xbe8560e3, 0xbf644029, 0x3f3e042f,
	  0xbfae074d, 0x3f8b6c21, 0x3fb12c8d, 0x3ec248b1, 0xbeb1ec6a, 0x3e8e8af6, 0x3f2d4ba4, 0x3dc6a1dc,
	  0xbe283f4e, 0xbe33fca7, 0x3d4248b1, 0x3fb12c8d, 0x3d0b9356, 0xbe8a34b3, 0x3ed71c7e, 0x3f3defc2 },
	{ 0xc0af67e9, 0xbe5bb4c1, 0xbf4beeb2, 0x3e1e756e, 0xc0dfe279, 0xbf892c4b, 0xbee45671, 0xc0d036ab,
	  0x40d5170e, 0x3f073d23, 0xbf219e05, 0xbe624785, 0xbed34648, 0xbf9e10e7, 0x3f9cc00d, 0x3ee39b9c,
	  0x3f8e9c33, 0x3c802320, 0x3fa8611f, 0x3fa4f9a3, 0x3e8e357f, 0x3b7f8db1, 0x3f28daba, 0x3ea482d3,
	  0xbcae5c10, 0x3e26ca8b, 0x3e17b77e, 0x3fb71808, 0x3f56ab5c, 0x3ed53889, 0xbd831017, 0x3d384386 },
	{ 0x3e46c4c8, 0x3e3b0538, 0xc02e0b2b, 0x3e619a90, 0x40c67b2c, 0xc0972bb7, 0xbf57a1fe, 0x3f36a001,
	  0x3fe66615, 0x3eadca02, 0x3e7ffb25, 0x3e287b8f, 0xbeda1623, 0xbf02d9bb, 0xc07c6142, 0xbf56f0da,
	  0xbe43cefd, 0xbdd63166, 0x3f99ddaa, 0xbfa040d4, 0xbd3a3a4b, 0xbccbb66b, 0x3f21c825, 0xbe98697f,
	  0xbcf39f2f, 0x3de8ec91, 0xbe1b20d1, 0x3f9ef300, 0x3d97b440, 0x3d25fa69, 0xbf228bb1, 0x3f246693 },
	{ 0xbf672ff6, 0xbfb98880, 0xc0eb72f4, 0x3e7a3782, 0x3ea7ec2e, 0xbefab7f2, 0xc0dfa2da, 0x3e717b27,
	  0x401d976c, 0x3eab7db2, 0x3f59b796, 0xbfa15b68, 0x4013124e, 0x3ef3a35e, 0xc0934bc7, 0xbea26be7,
	  0xbfadf90c, 0xbfec7547, 0x3f6683ae, 0xbefcaaf0, 0xbe8a7106, 0xbebc2a44, 0x3f10d696, 0xbdc9106c,
	  0xbe8221db, 0x3eae7e6a, 0xbd7caaf0, 0x3f6683ae, 0x3dcb98dc, 0x3f9ebf3b, 0x3d88e2f0, 0x3eef9d2e },
	{ 0xbf4f5175, 0x3e142698, 0xbe994e0c, 0xbf3fb443, 0xc097dd81, 0x3e0db8fe, 0x3f368107, 0xbfc5301c,
	  0x40835312, 0x3e174032, 0xc0adfb57, 0xbe9e4f12, 0x3f1be2c8, 0x3ee455d2, 0x3e45a79b, 0x3f4474c5,
	  0xbf58b77b, 0x3fadec9d, 0x3e222483, 0x3f4f667b, 0xbe5b9951, 0x3f2ba43d, 0x3d244c8c, 0x3e522899,
	  0x3c54f8cd, 0x3dcf667b, 0x3de65881, 0x3fadec9d, 0x3f7727b2, 0x3e8c9c8d, 0x3daf3ffa, 0xbec2fd60 }
};

static void port_test(void)
{
	int wrong = 0, rows = sizeof(port_matrices) / sizeof(port_matrices[0]);

	for (int n = 0; n < rows; n++)
	{
		__attribute__((aligned(16))) hkRotation r;
		__attribute__((aligned(16))) c_component_rotation q;
		float in[16], m[12], out[16];
		unsigned int word;

		memcpy(in, port_matrices[n], sizeof(in));
		memcpy(&r, in, 48);
		q.set(r);
		memcpy(out, &q, 16);
		for (int i = 0; i < 12; i++)
			m[i] = in[i] * 0.125f;
		memcpy(&r, m, 48);
		q.set(r);
		memcpy(out + 4, &q, 16);
		for (int i = 0; i < 12; i += 5)
			m[i] = in[i] < 0.0f ? 0.0f - in[i] : in[i];
		memcpy(&r, m, 48);
		q.set(r);
		memcpy(out + 8, &q, 16);
		for (int i = 0; i < 12; i++)
			m[i] = in[i + 4] * 0.25f;
		memcpy(&word, &in[12], 4);
		m[(word >> 3) % 3 * 5] += 3.0f;
		m[0] -= 1.0f;
		m[5] -= 1.0f;
		m[10] -= 1.0f;
		memcpy(&r, m, 48);
		q.set(r);
		memcpy(out + 12, &q, 16);
		wrong += memcmp(out, &port_matrices[n][16], sizeof(out)) != 0;
	}
	printf("%d of %d rows of rotations from a matrix otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a rotation set from a matrix");
}

#elif PORT_RESULT_TEST == 35
/* what the function calls: two default vectors, the table of surfaces, a
   surface's speed by its material, an entity's properties */
static float port_zero[4], port_up[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
vector3f *g_real_math_zero_vector3d = (vector3f *)port_zero;
vector3f *g_real_math_up3d = (vector3f *)port_up;
static char port_mesh[0x40];
static short port_surfaces[8][4];
s_slot_entry_list *g_structure_collision_bsp = (s_slot_entry_list *)port_mesh;
static float port_speed[4][3];
static long port_have[4], port_put, port_puts, port_erases;

bool structure_get_surface_velocity(long index, vector3f *result)
{
	if (!port_have[index & 3])
		return false;
	memcpy(result, port_speed[index & 3], 12);
	return true;
}

s_havok_property_word hkEntity::entity_property_erase(dword key)
{
	port_erases++;
	return s_havok_property_word(0);
}

void hkEntity::entity_property_put(dword key, s_havok_property_word value)
{
	port_puts++;
	port_put = value.m_data != 0;
}

/* sixteen reals and what the console's own code makes of them in four calls:
   a body on one to three surfaces by the last real's bits, on three, on two
   and on one. Of each call the three reals of the speed and a word of the
   state it leaves. The console adds each surface's root to the sum on its
   float unit and rounds the sum once. */
static unsigned long const port_bodies[][32] =
{
	{ 0x3f8f9001, 0x3ee5d82e, 0x3ef7893d, 0x3e881e1e, 0xbfee2d95, 0x3f7ddd5c, 0x3fae623f, 0x3ee7153e,
	  0x3e79e5ae, 0xbe7c3058, 0x3e3c4397, 0xbe51187c, 0xbe8308ed, 0x40df8ac0, 0xbfff37e4, 0x3e2cab77,
	  0xbf736705, 0xc03b332f, 0x4045497b, 0x00010002, 0xbecf0733, 0xc0841ac4, 0x3fd66a9a, 0x00010101,
	  0xbec2b8d1, 0xbf95c28c, 0x3f9dd463, 0x00010002, 0xbf1d9e37, 0xc09f82ee, 0x3f2a25a5, 0x00010002 },
	{ 0xbe25a00f, 0xbe1656ad, 0xbf838c54, 0xc01da636, 0xc0d0df57, 0xbec1cbaf, 0xbf9f684b, 0xbe1b406b,
	  0xc0116fa4, 0xbe3588fe, 0xbfc6ab17, 0xc02c493d, 0x3e3e7196, 0xbeaf983b, 0x40e32f57, 0x40c3944c,
	  0x3c469f8d, 0x411b0417, 0xc0a55fb3, 0x00010002, 0x41473658, 0x3f5d8fcf, 0xc0fcf564, 0x00010002,
	  0x3b9ee60b, 0x4078068c, 0xc0044c90, 0x00010002, 0xbee2eb3c, 0x418dfd96, 0xc0c50fc2, 0x00010002 },
	{ 0x40610253, 0xbf96d3e5, 0x3e3284a1, 0xc0170eb7, 0x40210a2b, 0xc00e6ff7, 0x3e9dea27, 0xc08638fc,
	  0xc09f7509, 0x3fe33657, 0x3e95e883, 0x3f4ad3dd, 0xbed5a38b, 0x406f70a3, 0xbeaa9a54, 0x3e97f2fc,
	  0x4004bc1c, 0x3fa1322a, 0xbeb19c2f, 0x00010002, 0x40a5eb23, 0x40497eb3, 0xbf5e033a, 0x00010002,
	  0x3f802fd6, 0xbf8eb2db, 0xbfc1b49f, 0x00010002, 0x408e01f6, 0xbf5540e9, 0xc0bcd265, 0x00010002 },
	{ 0xbf6fe96c, 0xbfd96afb, 0xbfab35bc, 0xbf38b91f, 0x3fbef469, 0xc03b09d2, 0xbff0dea7, 0x3ed65068,
	  0x3ef0c6ea, 0xbf1e2b75, 0x3f8f8ce6, 0xbebaf8ce, 0xbe0b5190, 0x40682985, 0x3ea4eb1b, 0x3fcdd5f1,
	  0x3efe77f2, 0x3d897834, 0xbfefe7f5, 0x00010002, 0x3f9f0af7, 0x3e2bd641, 0xc095f0f9, 0x00010002,
	  0xbee0dda6, 0xbf4d476c, 0xbfc22033, 0x00010002, 0xbfc5b651, 0x3f4e25e1, 0xbfe6e767, 0x00010002 },
	{ 0x40c3e4bc, 0xbefee477, 0x3e14ca43, 0x40f07892, 0xbf1dd9a8, 0x3ea732bd, 0x3f90841e, 0xc0557e4b,
	  0x3e27d419, 0xbf16f1d1, 0x4097614e, 0xc0df6321, 0x3f8f84af, 0x3ef13b51, 0x3f8acc72, 0x3f2f0ab4,
	  0x3e918ad6, 0x3ea093de, 0x4093e757, 0x00010002, 0x3fa52425, 0xbd02c4de, 0x4108cc06, 0x00010002,
	  0x3e918ad6, 0x3ea093de, 0x4093e757, 0x00010002, 0xbfbcae45, 0x402d7f8f, 0x41964b5b, 0x00010002 },
	{ 0x3f948990, 0xc057e46b, 0x3f317257, 0x3e229dc6, 0x3e7718fc, 0x40b43131, 0x40762eb2, 0x3ea049ff,
	  0xbf9cfded, 0x3fd7bec5, 0x40665e62, 0xbe57a555, 0xbe9de903, 0x40dfa6c5, 0xbfed6c06, 0xc0839368,
	  0xc05b1bd8, 0xc0c7c818, 0x40e3fc9b, 0x00010101, 0xc05b1bd8, 0xc0c7c818, 0x40e3fc9b, 0x00010101,
	  0x3f480f9c, 0xc03de27a, 0x4011796a, 0x00010001, 0x4086d73b, 0xc0946383, 0x3ecb4538, 0x00010002 }
};

/* one call: COUNT of the first three contacts are a surface's, each of a
   material of its own; the others, and one more of the first material, are
   held against the surfaces' direction */
static void port_body(float const *in, float *out, unsigned count, unsigned flag, unsigned have)
{
	static __attribute__((aligned(16))) char component_room[0x400];
	static __attribute__((aligned(16))) char body_room[0x100];
	static char entity[0x100];
	static s_havok_component_element48 contacts[8];
	static const unsigned char from[8][3] =
		{ { 0, 1, 2 }, { 9, 10, 11 }, { 3, 4, 5 }, { 12, 13, 14 }, { 6, 7, 8 }, { 15, 0, 3 }, { 1, 4, 7 }, { 2, 5, 8 } };
	s_havok_component *component = (s_havok_component *)component_room;
	s_havok_component_rigid_body *body = (s_havok_component_rigid_body *)body_room;
	unsigned word;

	memset(component_room, 0, sizeof(component_room));
	memset(body_room, 0x55, sizeof(body_room));
	memset(entity, 0, sizeof(entity));
	memset(contacts, 0, sizeof(contacts));
	*(void **)(port_mesh + 0x2c) = port_surfaces;
	for (int i = 0; i < 8; i++)
	{
		port_surfaces[i][3] = (short)(i == 3 ? 1 : i + 1);
		contacts[i].rigid_body_index_a = 0;
		*(long *)((char *)&contacts[i] + 0xc) = i < 6 ? i / 2 : 3;
		for (int j = 0; j < 3; j++)
			memcpy((float *)&contacts[i].normal + j, &in[from[i][j]], 4);
		contacts[i].surface_flags = (i == 6 || (!(i & 1) && (unsigned)(i / 2) < count)) ? 0x20 : 0;
	}
	for (int m = 1; m < 4; m++)
	{
		port_have[m] = (have >> m) & 1;
		for (int j = 0; j < 3; j++)
			port_speed[m][j] = in[(9 + (m - 1) * 3 + j * 5) & 15];
	}
	component->flags = flag << 18;
	component->contacts.data = contacts;
	component->contacts.size = 8;
	body->rigid_body = (hkRigidBody *)entity;
	port_put = port_puts = port_erases = 0;
	havok_body_update_surface_velocity(body, 0, component);
	memcpy(out, &body->conveyor_motion, 12);
	word = body->surface_velocity_mode | (port_put << 8) | (port_puts << 16) | (port_erases << 24);
	memcpy(out + 3, &word, 4);
}

/* Six rows made for the function's two limits. A length is less than 0.0001
   by under half a last digit, so it rounds to 0.0001: in the first two rows
   the length of the surfaces' direction, in the others that of the speed's
   direction. The console holds the root against the limit before it rounds
   it: the first two bodies get the default direction, which the contact that
   points upwards then counts against, and the others' speed is not made unit
   length. */
static unsigned long const port_limit_bodies[][32] =
{
	{ 0xb8ab2da6, 0x38724f2c, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x3e0c9130, 0x00000000, 0x3f800000, 0x3fa465ae, 0x00000000, 0x00000000, 0x3fc4dd00,
	  0x3eafb57c, 0x00000000, 0x00000000, 0x00010002, 0x401e00ac, 0x384a1fce, 0x3dea82ab, 0x00010002,
	  0x3f35f7d4, 0x37f24f2c, 0x00000000, 0x00010002, 0x3eafb57c, 0x00000000, 0x00000000, 0x00010002 },
	{ 0xb83f7f22, 0x38b2fc0f, 0xb7d2cc40, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x3fd0dfe0, 0x00000000, 0x3f800000, 0x3f899536, 0x3f057d60, 0xbf347afc, 0x3f474000,
	  0x40828bec, 0xbfe199bc, 0x00000000, 0x00010002, 0x405d6aab, 0xbf3324eb, 0x3fcf5a6a, 0x00010002,
	  0x3fb0aa66, 0xbeb809f8, 0x00000000, 0x00010002, 0x40828bec, 0xbfe199bc, 0x00000000, 0x00010002 },
	{ 0x00000000, 0x3fda4a40, 0x00000000, 0xb81507b1, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x388f79f8, 0x00000000, 0x3e99999a, 0xbd7cf680, 0xbf7c3558, 0xb8859365, 0x3fe20008,
	  0x3292eb7c, 0xb288c815, 0xb2189b54, 0x00010101, 0x4002e48a, 0x4002ffe7, 0x38258bc1, 0x00010101,
	  0xbcfcb50f, 0x3f5a4d9a, 0xb7950b67, 0x00010001, 0x3292eb7c, 0xb288c815, 0xb2189b54, 0x00010101 },
	{ 0x3fd1e114, 0xbe1b9d10, 0x3e34fbb0, 0xb77349ee, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x3892689b, 0xbf6ba8dc, 0x3e99999a, 0x00000000, 0x00000000, 0xb89309b4, 0x3f707400,
	  0x3295ec23, 0xb296911a, 0xb17920b1, 0x00010002, 0x3f65d3d7, 0xbe14cb67, 0x385dba09, 0x00010002,
	  0x38126ff8, 0xbd9bb746, 0xb6f3562b, 0x00010002, 0x3295ec23, 0xb296911a, 0xb17920b1, 0x00010002 },
	{ 0x380feb48, 0x38c07a96, 0x37a78817, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0xb89b897d, 0x00000000, 0x3e99999a, 0x3fa6e7ce, 0x00000000, 0x388cac19, 0x3f137e08,
	  0xb29f451b, 0x32900c63, 0x00000000, 0x00010002, 0x3fc88dbf, 0x390ad369, 0xb881a050, 0x00010002,
	  0x3f26eb15, 0x38a6990a, 0x00000000, 0x00010002, 0xb29f451b, 0x32900c63, 0x00000000, 0x00010002 },
	{ 0x37f7047e, 0xb8b4cacd, 0xb82cfc6c, 0x36b440d1, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x38bb9f0e, 0xbff0f1f8, 0x3e99999a, 0x00000000, 0x00000000, 0x383a07ac, 0x3f89c808,
	  0x32c01fcc, 0x323e7ea3, 0x30b8944a, 0x00010002, 0x3f65ace3, 0xb8124ef9, 0x38a5c112, 0x00010002,
	  0x320f19c1, 0xb185e5a6, 0x30097b1a, 0x00010002, 0x32c01fcc, 0x323e7ea3, 0x30b8944a, 0x00010002 }
};

/* the four calls of each row; returns how many rows differ from the console's words */
static int port_rows(unsigned long const (*bodies)[32], int rows)
{
	int wrong = 0;

	for (int n = 0; n < rows; n++)
	{
		float in[16], out[16];
		unsigned int bits;

		memcpy(in, bodies[n], sizeof(in));
		memcpy(&bits, &in[15], 4);
		bits >>= 3;
		port_body(in, out, 1 + bits % 3, (bits >> 4) & 1, 14 ^ (((bits >> 5) & 7) == 7 ? 2 : 0));
		port_body(in, out + 4, 3, 0, 14);
		port_body(in, out + 8, 2, 1, 14);
		port_body(in, out + 12, 1, 0, 14);
		wrong += memcmp(out, &bodies[n][16], sizeof(out)) != 0;
	}
	return wrong;
}

static void port_test(void)
{
	int rows = sizeof(port_bodies) / sizeof(port_bodies[0]), wrong = port_rows(port_bodies, rows);

	printf("%d of %d rows of a body's speed from its surfaces otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a body's speed from the surfaces under it");
	rows = sizeof(port_limit_bodies) / sizeof(port_limit_bodies[0]);
	wrong = port_rows(port_limit_bodies, rows);
	printf("%d of %d rows at the limit of 0.0001 otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a root is held against its limit before it is rounded");
}

#elif PORT_RESULT_TEST == 36
/* A speaker's share of a sound (0x192b90) takes two to the power of a
   distance. The Linux and the Windows program must ask the same library
   function for it: pow, as the source says, and never exp2, which only a
   Linux host's library has (compat/math.h). */
extern "C" int port_powers, port_powers_of_two, port_exp2s;

static void port_test(void)
{
	static const point3f places[4] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { -0.6f, 0.3f, 0.2f }, { 0.25f, -0.5f, 0.75f } };
	int calls = 0, in_range = 0;

	for (int i = 0; i < 4; i++)
	{
		for (long speaker = 0; speaker < 5; speaker++)
		{
			real share = sound_speaker_get_gain(&places[i], speaker, false);

			calls++;
			in_range += share >= 0.0f && share <= 1.0f;
		}
	}
	printf("%d calls: pow %d times, %d of them with two, exp2 %d times; %d shares from 0 to 1\n", calls, port_powers,
		port_powers_of_two, port_exp2s, in_range);
	port_check(port_exp2s == 0 && port_powers == calls && port_powers_of_two == calls,
		"a power of two asks pow, on every host the same function");
	port_check(in_range == calls, "a speaker's share of a sound");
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
	camera_spectator_get_forward(observer, out);
}
#elif PORT_RESULT_TEST == 19
static void port_direct(vector3f *out, real const *given)
{
	static byte room[sizeof(s_camera_director_state)];
	s_camera_director_state *state = (s_camera_director_state *)room;
	state->yaw = given[0];
	state->pitch = given[1];
	camera_director_get_forward(state, out);
}
#elif PORT_RESULT_TEST == 20
/* the file's start-up reads these */
extern real const g_placement_default_leaf_radius = 1.0f, g_placement_default_search_radius = 1.0f;
static void port_direct(vector3f *out, real const *given) { direction_from_angle_pair((s_angle_pair const *)given, out); }
#elif PORT_RESULT_TEST == 21
void unit_control_state_set_defaults(s_unit_control_input *) {}
static void port_direct(vector3f *out, real const *given)
{
	static byte input[0x100], state[0x100];
	memcpy(input, given, 8);
	simulation_control_to_actor_state((s_weapon_activity_result const *)input, (s_unit_control_input *)state);
	memcpy(out, state + 0x34, 12);
}
#else
static void port_direct(vector3f *out, real const *given)
{
	static byte place[0x100];
	real from[3] = { 0.0f, given[0], given[1] };
	byte *cursor = place;
	recorded_animation_on_shared_angles(place, (word *)from, &cursor);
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
	int result = real_pack_byte_rounded_down(0.0f, high, value);

	printf("2.5 on a scale from 0 to 1 gives the byte %d (the console %d)\n", result, 637 & 0xff);
	port_check(result == (637 & 0xff), "a real too large for its byte keeps the low bits");
}
#endif

extern "C" int __cdecl main(void)
{
	port_test();
	return port_failed != 0;
}
#endif
