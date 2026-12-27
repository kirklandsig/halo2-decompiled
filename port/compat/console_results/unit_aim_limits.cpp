// Check how the game clamps a unit's aim relative to its facing.
// Each case gives the forward and up vectors, right, left, down and up limits, and the direction to clamp.

#include "../../../src/unit_object_type.cpp"
#include "../../../src/clamped_arccosine.cpp"
#include "../../../src/unit_turn_motion.cpp"
#include "check.h"
#include "unit_aim.h"

s_record_pool *g_object_headers;
static point3f port_origin;
point3f *g_real_math_origin3d = &port_origin;
static real const *port_given; /* the frame's forward and up, the limits, the direction */

void object_get_facing_in_world(long, vector3f *forward, vector3f *up)
{
	memcpy(forward, port_given, sizeof(*forward));
	memcpy(up, port_given + 3, sizeof(*up));
}

void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
	vector3f const *forward, vector3f const *up)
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
		{ { 0x3e6e2300, 0x3f34f2fb, 0xbf2b060e, 0x3cf5defb, 0x3f2e6d02, 0x3f3b3931,
		    0xbf112068, 0x3f6b9838, 0xbef9a704, 0x3f6e7e90, 0xbf33eeaf, 0xbf3560ec, 0x3d818702 },
		  { 0xbf138c6c, 0x3e503e12, 0xbf4a9ee3 } },
		{ { 0x3f281603, 0x3f37466f, 0x3e731763, 0xbd5804f2, 0x3eb7107b, 0xbf6eb210,
		    0xbe1d13a8, 0x3eb386c0, 0xbf307c0a, 0x3f528cd8, 0xbe5cb289, 0x3f74ecce, 0xbe482421 },
		  { 0x3ed85e42, 0x3f5dc88e, 0xbe884c72 } },
		{ { 0x3f230f27, 0xbf2ae905, 0x3ec55b41, 0xbf1c6eb7, 0xbe079361, 0x3f47ca43,
		    0xbdbfce60, 0x3eab46c0, 0xbea0bb60, 0x3e7cc1a8, 0xbe2ac332, 0xbf6e3804, 0x3ea6eab5 },
		  { 0x3ed89534, 0xbf3e4b25, 0x3f04a7ac } },
		{ { 0x3f1d94c4, 0x3e616e0a, 0x3f41b8b6, 0x3db72a7c, 0xbf79377a, 0x3e5782d4,
		    0xbeaffd18, 0x3d2c1c60, 0xbf3ed2b4, 0x3e5dfeb8, 0xbe1a6672, 0x3f4ae745, 0xbf173fbd },
		  { 0x3f0f20be, 0x3f4c1a75, 0x3e68f8af } },
		{ { 0x3f0e1e3f, 0x3f0fcd67, 0xbf1d086b, 0xbef44916, 0x3f51b449, 0x3ea2fcf3,
		    0xbee4d6a4, 0x3d92c4b0, 0xbf012b00, 0x3e5d4c78, 0x3f2b03d8, 0xbf0a5fd5, 0xbf02edd3 },
		  { 0x3f405ace, 0x3dceabf8, 0xbf26f01b } },
		{ { 0x3f2b1221, 0x3e63308e, 0x3f35c84a, 0xbf2ab15b, 0x3f1a1987, 0x3ee0f928,
		    0xbf4e9de0, 0x3e708738, 0xbe635a48, 0x3f467fe6, 0x3f5d0100, 0x3effa782, 0x3d966921 },
		  { 0x3f5b0d83, 0x3e810f8c, 0x3ee7691d } }
	};
	/* In the first two cases one of the two angles is within its limits and stays as it was measured. The port adds the
	   three products of that measurement as the source has them and the console in another order. The other angles come
	   from the limits, and with them the direction is the console's bit by bit: unit_direction_from_frame_angles rounds
	   nothing on the way. */
	static int const allowed[][3] =
	{
		{ 0, 2, 0 }, { 0, 0, 2 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }
	};
	static s_record_pool pool;
	static s_unit_header header;
	/* Only the flags and aim limits of the animation record are read. */
	enum { animation_offset = 0x360 };
	static long room[0x100];
	s_unit_record *unit = (s_unit_record *)room;
	byte *state = (byte *)room + animation_offset;
	int wrong = 0;

	pool.data = (byte *)&header;
	header.unit = unit;
	g_object_headers = &pool;
	unit->animation_control_offset = animation_offset;
	state[0] = 1 << _aim_limits_bit;
	for (int i = 0; i < (int)(sizeof(clamps) / sizeof(clamps[0])); i++)
	{
		vector3f direction;
		port_given = (real const *)clamps[i].given;
		memcpy(state + offsetof(s_unit_animation_control, aim_angle_limits),
			port_given + 6, k_aim_limit_count * sizeof(real));
		memcpy(&direction, port_given + 10, sizeof(direction));
		wrong += !unit_clamp_aim_direction(0, &direction, false) ||
			!port_same(direction.n, (real const *)clamps[i].after, allowed[i], 3);
	}
	printf("%d of 6 directions otherwise than the console's\n", wrong);
	port_check(!wrong, "a unit's aim held to the limits of its seat");
}
