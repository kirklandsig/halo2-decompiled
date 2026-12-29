// Check how the game clamps a unit's aim relative to its facing.
// Each case gives the forward and up vectors, right, left, down and up limits, and the direction to clamp.

#include "../../../src/characters/unit_object_type.cpp"
#include "../../../src/base/math/clamped_arccosine.cpp"
#include "../../../src/characters/unit_turn_motion.cpp"
#include "check.h"
#include "unit_aim.h"

s_record_pool *g_object_headers;
static point3f port_origin;
point3f *g_real_math_origin3d = &port_origin;

/* Each input and expected result is stored as the bits of its floats. */
struct s_aim_input
{
	dword forward[3], up[3], limits[k_aim_limit_count], direction[3];
};
static s_aim_input const *port_aim_input;

struct s_unit_with_animation
{
	s_unit_record unit;
	s_unit_animation_control animation;
};

/* Clamping reads the limits and flags without sampling any animation channels. */
c_animation_channel::c_animation_channel() {}

void object_get_facing_in_world(long, vector3f *forward, vector3f *up)
{
	memcpy(forward, port_aim_input->forward, sizeof(*forward));
	memcpy(up, port_aim_input->up, sizeof(*up));
}

void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
	vector3f const *forward, vector3f const *up)
{
	out->scale = 1.0f;
	out->forward = *forward;
	cross3f(up, forward, &out->left);
	out->up = *up;
	out->position = *position;
}

static void port_test(void)
{
	static struct { s_aim_input given; dword after[3]; } const clamps[] =
	{
		{ { { 0x3e6e2300, 0x3f34f2fb, 0xbf2b060e }, { 0x3cf5defb, 0x3f2e6d02, 0x3f3b3931 },
		    { 0xbf112068, 0x3f6b9838, 0xbef9a704, 0x3f6e7e90 }, { 0xbf33eeaf, 0xbf3560ec, 0x3d818702 } },
		  { 0xbf138c6c, 0x3e503e12, 0xbf4a9ee3 } },
		{ { { 0x3f281603, 0x3f37466f, 0x3e731763 }, { 0xbd5804f2, 0x3eb7107b, 0xbf6eb210 },
		    { 0xbe1d13a8, 0x3eb386c0, 0xbf307c0a, 0x3f528cd8 }, { 0xbe5cb289, 0x3f74ecce, 0xbe482421 } },
		  { 0x3ed85e42, 0x3f5dc88e, 0xbe884c72 } },
		{ { { 0x3f230f27, 0xbf2ae905, 0x3ec55b41 }, { 0xbf1c6eb7, 0xbe079361, 0x3f47ca43 },
		    { 0xbdbfce60, 0x3eab46c0, 0xbea0bb60, 0x3e7cc1a8 }, { 0xbe2ac332, 0xbf6e3804, 0x3ea6eab5 } },
		  { 0x3ed89534, 0xbf3e4b25, 0x3f04a7ac } },
		{ { { 0x3f1d94c4, 0x3e616e0a, 0x3f41b8b6 }, { 0x3db72a7c, 0xbf79377a, 0x3e5782d4 },
		    { 0xbeaffd18, 0x3d2c1c60, 0xbf3ed2b4, 0x3e5dfeb8 }, { 0xbe1a6672, 0x3f4ae745, 0xbf173fbd } },
		  { 0x3f0f20be, 0x3f4c1a75, 0x3e68f8af } },
		{ { { 0x3f0e1e3f, 0x3f0fcd67, 0xbf1d086b }, { 0xbef44916, 0x3f51b449, 0x3ea2fcf3 },
		    { 0xbee4d6a4, 0x3d92c4b0, 0xbf012b00, 0x3e5d4c78 }, { 0x3f2b03d8, 0xbf0a5fd5, 0xbf02edd3 } },
		  { 0x3f405ace, 0x3dceabf8, 0xbf26f01b } },
		{ { { 0x3f2b1221, 0x3e63308e, 0x3f35c84a }, { 0xbf2ab15b, 0x3f1a1987, 0x3ee0f928 },
		    { 0xbf4e9de0, 0x3e708738, 0xbe635a48, 0x3f467fe6 }, { 0x3f5d0100, 0x3effa782, 0x3d966921 } },
		  { 0x3f5b0d83, 0x3e810f8c, 0x3ee7691d } }
	};
	/* Each row gives the allowed difference from the console in steps of the last digit, in every build.
	   The first two cases keep the measured pitch. The fifth keeps the measured yaw. The other three clamp both angles.
	   In unit_vector_to_frame the port adds the three products in source order. The console adds them in another order.
	   Only the first two cases need an allowance. The fifth matches exactly despite keeping its measured yaw.
	   When both angles come from the limits, the direction matches bit for bit because
	   unit_direction_from_frame_angles rounds only the final coordinates. */
	static int const allowed[][3] =
	{
		{ 0, 2, 0 }, { 0, 0, 2 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }
	};
	static s_record_pool pool;
	static s_unit_header header;
	static s_unit_with_animation actor;
	int wrong = 0;

	pool.data = (byte *)&header;
	header.unit = &actor.unit;
	g_object_headers = &pool;
	actor.unit.animation_control_offset = offsetof(s_unit_with_animation, animation);
	actor.animation.aim_limits_on = true;
	for (int i = 0; i < NUMBEROF(clamps); i++)
	{
		auto const &test = clamps[i];
		vector3f direction;
		port_aim_input = &test.given;
		memcpy(actor.animation.aim_angle_limits, test.given.limits, sizeof(test.given.limits));
		memcpy(&direction, test.given.direction, sizeof(direction));
		wrong += !unit_clamp_aim_direction(0, &direction, false) ||
			!port_same(direction.n, (real const *)test.after, allowed[i], NUMBEROF(test.after));
	}
	printf("%d of %d directions otherwise than the console's\n", wrong, (int)NUMBEROF(clamps));
	port_check(!wrong, "a unit's aim held to the limits of its seat");
}
