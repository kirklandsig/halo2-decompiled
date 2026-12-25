// port/compat/two_forms/camera_shake.cpp: the camera shake, camera_effects_apply_motion. Its three angles share one
// random draw, its three offsets another, and a call takes six.
// @part a differ: the camera shake

#include "../../../src/camera_effects.cpp"
#include "numbers.h"

static s_camera_effects_globals port_speed;
static s_rumble_globals port_table;
static s_random_globals port_random;
static transform4x3f port_identity;
static real port_angles[3];
static point3f port_offset;
s_camera_effects_globals *g_camera_effects_globals = &port_speed;
s_rumble_globals *g_rumble_state = &port_table;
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

	port_speed.flags = 1;
	*(real *)&port_speed.shake_strength = 1.0f;
	port_speed.shake_angles[0] = port_speed.shake_angles[1] = port_speed.shake_angles[2] = 1.0f;
	port_speed.shake_distance.x = port_speed.shake_distance.y = port_speed.shake_distance.z = 1.0f;
	port_random.seed = port_seed;
	for (int i = 0; i < 1000; i++)
	{
		camera_effects_apply_motion(0, &matrix);
		port_step();
		port_step();
		long angle = port_bits(port_draw() * 2.0f - 1.0f);
		port_step();
		port_step();
		long offset = port_bits(port_draw() * 2.0f - 1.0f);
		for (int j = 0; j < 3; j++)
		{
			port_put('a', true, angle, port_bits(port_angles[j]));
			port_put('a', true, offset, port_bits((&port_offset.x)[j]));
		}
		port_put('a', true, (long)port_seed, (long)port_random.seed);
	}
}
