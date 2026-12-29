// Tests the camera shake that camera_effects_apply_motion produces and how far it advances the random seed.
// With GAME_BUILD on, the angles share one random draw and the offsets share another.
// @part a differ: the camera shake

#include "../../../src/effects/camera_effects.cpp"
#include "numbers.h"

static s_camera_effects_globals port_effects;
static s_rumble_globals port_rumble;
static s_random_globals port_random;
static transform4x3f port_zero_transform;
static real port_angles[3];
static point3f port_offset;
s_camera_effects_globals *g_camera_effects_globals = &port_effects;
s_rumble_globals *g_rumble_state = &port_rumble;
s_random_globals *g_random_seeds = &port_random;
transform4x3f *g_real_math_identity_matrix4x3 = &port_zero_transform;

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

/* Advance the seed three times and return the bits of the third draw
   scaled to the range from -1 to 1. The console uses this draw for
   all three components of the group. */
static long port_shake_draw(void)
{
	port_step();
	port_step();
	return port_bits(port_between(-1.0f, 1.0f));
}

static void port_test(void)
{
	transform4x3f matrix = port_zero_transform;

	port_effects.shake_flags = k_camera_shake_active_flag;
	*(real *)&port_effects.shake_strength = 1.0f;
	port_effects.shake_angles[0] = port_effects.shake_angles[1] = port_effects.shake_angles[2] = 1.0f;
	port_effects.shake_distance.x = port_effects.shake_distance.y = port_effects.shake_distance.z = 1.0f;
	port_random.local_seed = port_seed;
	for (int i = 0; i < 1000; i++)
	{
		camera_effects_apply_motion(0, &matrix);
		long angle = port_shake_draw();
		long offset = port_shake_draw();
		real const coordinates[] = { port_offset.x, port_offset.y, port_offset.z };
		for (unsigned int j = 0; j < NUMBEROF(port_angles); j++)
		{
			port_put('a', true, angle, port_bits(port_angles[j]));
			port_put('a', true, offset, port_bits(coordinates[j]));
		}
		port_put('a', true, (long)port_seed, (long)port_random.local_seed);
	}
}
